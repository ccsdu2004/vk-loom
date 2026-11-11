#include <loom/Renderer.h>

#include <loom/BoundingBox.h>
#include <loom/Camera.h>
#include <loom/Window.h>
#include <loom/internal/Buffer.h>
#include <loom/internal/FrameContextState.h>
#include <loom/internal/ResourceFactory.h>
#include <loom/internal/ResourceManager.h>
#include <loom/internal/Texture.h>

#include "device/VulkanCommandBuffer.h"
#include "device/VulkanContext.h"
#include "device/VulkanGraphBackend.h"
#include "device/VulkanGpuDriven.h"
#include "device/VulkanMaterial.h"
#include "device/VulkanPipelineCache.h"
#include "policy/CommandPoolPoliciesInternal.h"
#include "policy/GpuDrivenPoliciesInternal.h"
#include "policy/SyncPoliciesInternal.h"

#if defined(LOOM_VMA_FOUND)
#include "policy/AllocatorPoliciesInternal.h"
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
#include <utility>
#include <vector>

namespace loom {
namespace {

Expected<void, Error> validateProfile(const Profile& profile) {
    if (!profile.sync || !profile.lifetime || !profile.submit ||
        !profile.backend || !profile.allocator || !profile.cull ||
        !profile.command_pool || !profile.present) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::create: every Profile slot must be populated"};
    }

    const bool external_sync = profile.sync->supportsExternalInjection();
    const bool auto_lifetime =
        std::strcmp(profile.lifetime->name(), "AutoLifetimePolicy") == 0;
    if (external_sync && auto_lifetime) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "ExternalSyncPolicy cannot be combined with "
                     "AutoLifetimePolicy"};
    }

    const bool gpu_driven =
        std::strcmp(profile.submit->name(), "GpuDrivenSubmitPolicy") == 0;
    const bool gpu_cull =
        std::strcmp(profile.cull->name(), "GpuCullPolicy") == 0;
    if ((gpu_driven || gpu_cull) &&
        !profile.backend->supportsComputePasses()) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "GPU-driven submission and culling require a backend "
                     "with compute pass support"};
    }

    return {};
}

void addDefaultForwardPass(RenderGraph& graph) {
    graph.addPass("forward", [](PassBuilder& builder) {
        const TextureHandle depth =
            builder.createDepth("depth", DepthDesc{});
        builder.write(ResourceHandle{depth});
        builder.writeSwapchain();
        builder.submitItems();
    });
}

struct GpuResourceLifetime {
    ~GpuResourceLifetime() { release(); }

    void release() noexcept {
        if (destroy) {
            std::function<void()> action = std::move(destroy);
            destroy = nullptr;
            action();
        }
    }

    std::function<void()> destroy;
};

VkFormat toVulkanFormat(TextureFormat format) noexcept {
    switch (format) {
        case TextureFormat::RGBA8_UNORM:
            return VK_FORMAT_R8G8B8A8_UNORM;
        case TextureFormat::RGBA8_SRGB:
            return VK_FORMAT_R8G8B8A8_SRGB;
        case TextureFormat::RGBA16_FLOAT:
            return VK_FORMAT_R16G16B16A16_SFLOAT;
        case TextureFormat::RGBA32_FLOAT:
            return VK_FORMAT_R32G32B32A32_SFLOAT;
    }
    return VK_FORMAT_R8G8B8A8_UNORM;
}

uint32_t textureFormatBytes(TextureFormat format) noexcept {
    switch (format) {
        case TextureFormat::RGBA8_UNORM:
        case TextureFormat::RGBA8_SRGB:
            return 4;
        case TextureFormat::RGBA16_FLOAT:
            return 8;
        case TextureFormat::RGBA32_FLOAT:
            return 16;
    }
    return 4;
}

FrameParams makeFrameParams(const Camera* camera, const Camera& default_camera,
                            float elapsed_time) {
    const Camera& active = camera != nullptr ? *camera : default_camera;
    FrameParams params;
    params.view_matrix = active.view();
    params.projection_matrix = active.projection();
    params.camera_position = active.position();
    params.time_seconds = elapsed_time;
    return params;
}

}  // namespace

struct Renderer::Impl {
    Impl(Window& window_ref, Profile&& profile_ref)
        : window(&window_ref),
          profile(std::move(profile_ref)),
          resource_manager(std::make_shared<ResourceManager>()),
          graph(detail::ResourceFactory::makeRenderGraph(*profile.submit)),
          start_time(std::chrono::steady_clock::now()) {}

    ~Impl() {
        if (auto* binding = detail::asGpuCullBackendBinding(*profile.cull)) {
            binding->setGpuDrivenBackend(nullptr);
        }
        if (context != nullptr) {
            (void)context->waitIdle();
        }
        if (resource_manager != nullptr) {
            resource_manager->deletionQueue().process(
                std::numeric_limits<uint64_t>::max());
        }
        for (const auto& resource : gpu_resources) {
            if (auto locked = resource.lock()) {
                locked->release();
            }
        }
        gpu_resources.clear();

        if (context != nullptr && item_transform_token) {
            (void)context->waitIdle();
            context->destroyBuffer(item_transform_allocation);
            item_transform_token.reset();
        }

        if (profile.sync) {
            for (size_t index = 0; index < frame_sync_valid.size(); ++index) {
                if (frame_sync_valid[index]) {
                    profile.sync->destroyFrameSync(frame_syncs[index]);
                    frame_sync_valid[index] = false;
                }
            }
            profile.sync.reset();
        }

        if (profile.command_pool) {
            for (size_t index = 0; index < command_pool_valid.size(); ++index) {
                if (command_pool_valid[index]) {
                    profile.command_pool->release(
                        command_pool_tokens[index]);
                    command_pool_valid[index] = false;
                }
            }
            profile.command_pool.reset();
        }
    }

    bool ensureItemTransformCapacity(uint32_t count) {
        if (count <= item_transform_capacity && item_transform_token) {
            return true;
        }
        if (context == nullptr) {
            return false;
        }

        const uint32_t capacity = std::max(count, 64u);
        auto created = context->createMappedBuffer(
            static_cast<uint64_t>(capacity) * sizeof(glm::mat4),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        if (!created) {
            return false;
        }

        if (item_transform_token) {
            (void)context->waitIdle();
            context->destroyBuffer(item_transform_allocation);
        }
        item_transform_allocation = *created;
        item_transform_capacity = capacity;
        item_transform_token =
            std::make_unique<Buffer>("frame.item_transforms");
        item_transform_token->setNativeHandle(
            reinterpret_cast<void*>(item_transform_allocation.buffer));
        item_transform_token->setNativeMemory(
            reinterpret_cast<void*>(item_transform_allocation.memory));
        item_transform_token->setMappedData(item_transform_allocation.mapped);
        item_transform_token->setSizeBytes(item_transform_allocation.size);
        return true;
    }

    Window*                          window = nullptr;
    Profile                          profile;
    std::shared_ptr<ResourceManager> resource_manager;
    std::shared_ptr<detail::VulkanContext> context;
    std::unique_ptr<detail::VulkanGraphBackend> backend;
    std::shared_ptr<detail::VulkanPipelineCache> pipeline_cache;
    std::shared_ptr<detail::VulkanGpuDrivenBackend> gpu_driven;
    std::vector<std::weak_ptr<GpuResourceLifetime>> gpu_resources;
    detail::BufferAllocation         item_transform_allocation;
    std::unique_ptr<Buffer>          item_transform_token;
    uint32_t                         item_transform_capacity = 0;
    RenderGraph                      graph;
    std::unique_ptr<detail::VulkanCommandBuffer> active_command_buffer;

    Camera*                  camera = nullptr;
    Camera                   default_camera;
    std::vector<RenderItem>  items;
    detail::FrameContextState frame_state;
    FrameParams               frame_params;
    std::array<FrameSync, detail::VulkanContext::kMaxFramesInFlight>
        frame_syncs{};
    std::array<bool, detail::VulkanContext::kMaxFramesInFlight>
        frame_sync_valid{};
    std::array<CommandPoolToken, detail::VulkanContext::kMaxFramesInFlight>
        command_pool_tokens{};
    std::array<bool, detail::VulkanContext::kMaxFramesInFlight>
        command_pool_valid{};

    std::chrono::steady_clock::time_point start_time;
    uint32_t frame_index = 0;
    uint64_t retire_value = 0;
    uint32_t slot = 0;
    uint32_t image_index = 0;
    bool     in_frame = false;
    bool     frame_begun = false;
};

Renderer::Renderer(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}

Renderer::~Renderer() = default;

Renderer::Renderer(Renderer&&) noexcept = default;

Renderer& Renderer::operator=(Renderer&&) noexcept = default;

Expected<Renderer, Error> Renderer::create(Window& window, Profile profile) {
    if (window.nativeHandle() == nullptr || window.width() == 0 ||
        window.height() == 0) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::create: window has no native surface"};
    }

    auto validation = validateProfile(profile);
    if (!validation) {
        return validation.error();
    }

    const PresentMode present_mode = profile.present->preferredMode();

    auto context = detail::VulkanContext::create(
        window.nativeHandle(), window.width(), window.height(), present_mode);
    if (!context) {
        return context.error();
    }

    auto impl = std::make_unique<Impl>(window, std::move(profile));
    impl->context = std::shared_ptr<detail::VulkanContext>(
        std::move(*context));
#if defined(LOOM_VMA_FOUND)
    if (auto* allocator_binding =
            detail::asVulkanAllocatorBinding(*impl->profile.allocator)) {
        allocator_binding->attachVma(impl->context->device(),
                                     impl->context->vmaAllocator());
    }
#endif
    impl->context->setAllocatorPolicy(impl->profile.allocator.get());

    const VkExtent2D extent = impl->context->extent();
    const float aspect =
        extent.height > 0
            ? static_cast<float>(extent.width) / static_cast<float>(extent.height)
            : 1.0f;
    impl->default_camera.setPerspective(45.0f, aspect, 0.1f, 100.0f);
    impl->default_camera.lookAt(glm::vec3(0.0f, 0.0f, 3.0f), glm::vec3(0.0f),
                                glm::vec3(0.0f, 1.0f, 0.0f));

    if (auto* sync = detail::asVulkanSyncPolicy(*impl->profile.sync)) {
        if (!sync->initialize(impl->context->device(),
                              detail::VulkanContext::kMaxFramesInFlight)) {
            std::fprintf(stderr,
                         "loom: Renderer::create: failed to initialize the "
                         "Vulkan sync policy; using CPU timing\n");
        }
    }
    if (auto* command_pool =
            detail::asVulkanCommandPoolPolicy(*impl->profile.command_pool)) {
        if (!command_pool->initialize(impl->context->device(),
                                      impl->context->graphicsQueueFamily())) {
            std::fprintf(stderr,
                         "loom: Renderer::create: failed to initialize the "
                         "Vulkan command pool policy\n");
        }
    }
    impl->backend =
        std::make_unique<detail::VulkanGraphBackend>(*impl->context);
    impl->pipeline_cache =
        std::make_shared<detail::VulkanPipelineCache>(*impl->context);
    if (detail::asGpuCullBackendBinding(*impl->profile.cull) != nullptr) {
        if (impl->context->supportsCompute()) {
            impl->gpu_driven =
                std::make_shared<detail::VulkanGpuDrivenBackend>(
                    *impl->context, *impl->pipeline_cache);
        } else {
            std::fprintf(stderr,
                         "loom: Renderer::create: no compute-capable queue; "
                         "GpuCullPolicy falls back to CPU frustum culling\n");
        }
    }
    if (auto* gpu_cull =
            detail::asGpuCullBackendBinding(*impl->profile.cull)) {
        gpu_cull->setGpuDrivenBackend(impl->gpu_driven);
    }
    impl->backend->onSwapchainRecreated();
    impl->graph = detail::ResourceFactory::makeRenderGraph(
        *impl->profile.submit, impl->backend.get());
    addDefaultForwardPass(impl->graph);
    if (!impl->graph.compile()) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::create: failed to compile the default forward "
                     "pass"};
    }

    return Renderer(std::move(impl));
}

Expected<MeshOwner, Error> Renderer::createMesh(MeshData mesh_data) {
    if (impl_ == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createMesh: renderer is empty"};
    }

    auto mesh = detail::ResourceFactory::makeMesh(mesh_data);
    if (!mesh) {
        return mesh.error();
    }

    detail::BufferAllocation vertex_buffer;
    detail::BufferAllocation index_buffer;

    if (!mesh_data.vertex_data.empty()) {
        auto uploaded = impl_->context->uploadBuffer(
            std::span<const std::byte>(mesh_data.vertex_data),
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        if (!uploaded) {
            return uploaded.error();
        }
        vertex_buffer = *uploaded;
    }

    if (!mesh_data.indices.empty()) {
        const auto* index_bytes =
            reinterpret_cast<const std::byte*>(mesh_data.indices.data());
        auto uploaded = impl_->context->uploadBuffer(
            std::span<const std::byte>(
                index_bytes,
                mesh_data.indices.size() * sizeof(uint32_t)),
            VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        if (!uploaded) {
            impl_->context->destroyBuffer(vertex_buffer);
            return uploaded.error();
        }
        index_buffer = *uploaded;
    }

    detail::MeshGpuData gpu;
    gpu.vertex_buffer = reinterpret_cast<void*>(vertex_buffer.buffer);
    gpu.index_buffer = reinterpret_cast<void*>(index_buffer.buffer);
    gpu.vertex_bytes = vertex_buffer.size;
    gpu.index_bytes = index_buffer.size;

    std::weak_ptr<detail::VulkanContext> weak_context = impl_->context;
    auto lifetime = std::make_shared<GpuResourceLifetime>();
    lifetime->destroy = [weak_context, vertex_buffer, index_buffer]() mutable {
        if (auto context = weak_context.lock()) {
            (void)context->waitIdle();
            context->destroyBuffer(vertex_buffer);
            context->destroyBuffer(index_buffer);
        }
    };
    gpu.destroy = [lifetime]() { lifetime->release(); };
    impl_->gpu_resources.push_back(lifetime);

    detail::ResourceFactory::attachMeshGpuData(**mesh, std::move(gpu));
    return impl_->resource_manager->adopt(mesh->release());
}

Expected<MaterialOwner, Error> Renderer::createMaterial(MaterialDesc desc) {
    if (impl_ == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createMaterial: renderer is empty"};
    }

    auto material = detail::ResourceFactory::makeMaterial(desc);
    if (!material) {
        return material.error();
    }

    auto gpu = detail::createVulkanMaterial(*impl_->context, desc,
                                            impl_->context);
    if (!gpu) {
        return gpu.error();
    }
    detail::ResourceFactory::attachMaterialGpuData(**material,
                                                   std::move(*gpu));

    auto& stored_gpu = const_cast<detail::MaterialGpuData&>(
        detail::ResourceFactory::materialGpuData(**material));
    std::function<void()> previous_destroy = stored_gpu.destroy;
    std::weak_ptr<detail::VulkanPipelineCache> weak_cache =
        impl_->pipeline_cache;
    const void* material_key = &stored_gpu;
    auto lifetime = std::make_shared<GpuResourceLifetime>();
    lifetime->destroy = [weak_cache, material_key, previous_destroy]() {
        if (auto cache = weak_cache.lock()) {
            cache->removeMaterial(material_key);
        }
        if (previous_destroy) {
            previous_destroy();
        }
    };
    stored_gpu.destroy = [lifetime]() { lifetime->release(); };
    impl_->gpu_resources.push_back(lifetime);

    return impl_->resource_manager->adopt(material->release());
}

Expected<TextureOwner, Error> Renderer::createTexture(
    const TextureDesc& desc, std::span<const std::byte> pixels) {
    if (impl_ == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createTexture: renderer is empty"};
    }
    if (desc.width == 0 || desc.height == 0) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::createTexture: invalid texture extent"};
    }
    if (desc.mip_levels != 1 || desc.array_layers != 1) {
        return Error{Error::Code::NotImplemented,
                     "Renderer::createTexture: only single mip/layer uploads "
                     "are supported"};
    }

    const uint64_t expected_bytes =
        static_cast<uint64_t>(desc.width) * desc.height *
        textureFormatBytes(desc.format);
    if (pixels.size() != expected_bytes) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::createTexture: pixel data size does not match "
                     "the texture descriptor"};
    }

    const VkFormat format = toVulkanFormat(desc.format);
    auto image = impl_->context->createImage(
        desc.width, desc.height, 1, 1, 1, format,
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    if (!image) {
        return image.error();
    }

    auto uploaded = impl_->context->uploadImage(*image, desc.width, desc.height,
                                                pixels);
    if (!uploaded) {
        impl_->context->destroyImage(*image);
        return uploaded.error();
    }

    VkImageViewCreateInfo view_info{};
    view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image = image->image;
    view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view_info.format = format;
    view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    view_info.subresourceRange.levelCount = 1;
    view_info.subresourceRange.layerCount = 1;

    VkImageView view = VK_NULL_HANDLE;
    if (vkCreateImageView(impl_->context->device(), &view_info, nullptr,
                          &view) != VK_SUCCESS) {
        impl_->context->destroyImage(*image);
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createTexture: vkCreateImageView failed"};
    }

    auto texture = std::make_unique<Texture>("uploaded_texture");
    texture->setNativeView(reinterpret_cast<void*>(view));

    detail::ImageAllocation allocation = *image;
    std::weak_ptr<detail::VulkanContext> weak_context = impl_->context;
    texture->setDestroy([weak_context, allocation, view]() mutable {
        if (auto context = weak_context.lock()) {
            (void)context->waitIdle();
            vkDestroyImageView(context->device(), view, nullptr);
            context->destroyImage(allocation);
        }
    });

    return impl_->resource_manager->adopt(texture.release());
}

void Renderer::setCamera(Camera* camera) noexcept {
    if (impl_ != nullptr) {
        impl_->camera = camera;
    }
}

float Renderer::gpuFrameTimeSeconds() const noexcept {
    if (impl_ == nullptr || impl_->context == nullptr) {
        return 0.0f;
    }
    return impl_->context->lastGpuFrameTimeSeconds();
}

void Renderer::draw(MeshHandle mesh, MaterialHandle material) {
    draw(mesh, material, glm::mat4(1.0f));
}

void Renderer::draw(MeshHandle mesh, MaterialHandle material,
                    const glm::mat4& world_transform) {
    if (impl_ == nullptr) {
        return;
    }

    RenderItem item;
    item.mesh = mesh;
    item.material = material;
    item.world_transform = world_transform;
    if (mesh) {
        item.bounds = transformBounds(mesh.get()->localBounds(), world_transform);
    }
    impl_->items.push_back(item);
}

void Renderer::submit(std::span<const RenderItem> items) {
    if (impl_ == nullptr) {
        return;
    }

    for (const RenderItem& incoming : items) {
        RenderItem item = incoming;
        if (!item.bounds.isValid() && item.mesh) {
            item.bounds = transformBounds(item.mesh.get()->localBounds(),
                                          item.world_transform);
        }
        impl_->items.push_back(item);
    }
}

RenderGraph& Renderer::graph() noexcept {
    return impl_->graph;
}

Expected<void, Error> Renderer::setSyncPolicy(
    std::unique_ptr<SyncPolicy> policy) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setSyncPolicy: renderer is empty"};
    }
    if (impl_->in_frame) {
        return Error{Error::Code::PolicyChangeMidFrame,
                     "Renderer::setSyncPolicy: cannot change policies while a "
                     "frame is in flight"};
    }
    if (!policy) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setSyncPolicy: policy is null"};
    }

    if (impl_->profile.sync) {
        for (size_t index = 0; index < impl_->frame_sync_valid.size();
             ++index) {
            if (!impl_->frame_sync_valid[index]) {
                continue;
            }
            impl_->profile.sync->waitForFrame(impl_->frame_syncs[index]);
            impl_->profile.sync->destroyFrameSync(impl_->frame_syncs[index]);
            impl_->frame_sync_valid[index] = false;
        }
    }

    std::unique_ptr<SyncPolicy> previous = std::move(impl_->profile.sync);
    impl_->profile.sync = std::move(policy);
    auto validation = validateProfile(impl_->profile);
    if (!validation) {
        impl_->profile.sync = std::move(previous);
        return validation.error();
    }
    if (auto* sync = detail::asVulkanSyncPolicy(*impl_->profile.sync)) {
        if (!sync->initialize(impl_->context->device(),
                              detail::VulkanContext::kMaxFramesInFlight)) {
            std::fprintf(stderr,
                         "loom: Renderer::setSyncPolicy: failed to initialize "
                         "the Vulkan sync policy\n");
        }
    }
    return {};
}

Expected<void, Error> Renderer::setSubmitPolicy(
    std::unique_ptr<SubmitPolicy> policy) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setSubmitPolicy: renderer is empty"};
    }
    if (impl_->in_frame) {
        return Error{Error::Code::PolicyChangeMidFrame,
                     "Renderer::setSubmitPolicy: cannot change policies while a "
                     "frame is in flight"};
    }
    if (!policy) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setSubmitPolicy: policy is null"};
    }

    std::unique_ptr<SubmitPolicy> previous = std::move(impl_->profile.submit);
    impl_->profile.submit = std::move(policy);
    auto validation = validateProfile(impl_->profile);
    if (!validation) {
        impl_->profile.submit = std::move(previous);
        return validation.error();
    }
    detail::ResourceFactory::rebindSubmitPolicy(impl_->graph,
                                                *impl_->profile.submit);
    return {};
}

Expected<void, Error> Renderer::setBackendPolicy(
    std::unique_ptr<BackendPolicy> policy) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setBackendPolicy: renderer is empty"};
    }
    if (impl_->in_frame) {
        return Error{Error::Code::PolicyChangeMidFrame,
                     "Renderer::setBackendPolicy: cannot change policies while "
                     "a frame is in flight"};
    }
    if (!policy) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setBackendPolicy: policy is null"};
    }

    std::unique_ptr<BackendPolicy> previous =
        std::move(impl_->profile.backend);
    impl_->profile.backend = std::move(policy);
    auto validation = validateProfile(impl_->profile);
    if (!validation) {
        impl_->profile.backend = std::move(previous);
        return validation.error();
    }
    return {};
}

Expected<void, Error> Renderer::setAllocatorPolicy(
    std::unique_ptr<AllocatorPolicy> policy) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setAllocatorPolicy: renderer is empty"};
    }
    if (impl_->in_frame) {
        return Error{Error::Code::PolicyChangeMidFrame,
                     "Renderer::setAllocatorPolicy: cannot change policies "
                     "while a frame is in flight"};
    }
    if (!policy) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setAllocatorPolicy: policy is null"};
    }
    if (impl_->context != nullptr &&
        impl_->context->policyAllocationCount() > 0) {
        return Error{
            Error::Code::InvalidPolicyCombination,
            "Renderer::setAllocatorPolicy: GPU buffers allocated by the "
            "current allocator policy still exist"};
    }
    impl_->profile.allocator = std::move(policy);
#if defined(LOOM_VMA_FOUND)
    if (auto* allocator_binding =
            detail::asVulkanAllocatorBinding(*impl_->profile.allocator)) {
        allocator_binding->attachVma(impl_->context->device(),
                                     impl_->context->vmaAllocator());
    }
#endif
    impl_->context->setAllocatorPolicy(impl_->profile.allocator.get());
    return {};
}

Expected<void, Error> Renderer::setCullPolicy(
    std::unique_ptr<CullPolicy> policy) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setCullPolicy: renderer is empty"};
    }
    if (impl_->in_frame) {
        return Error{Error::Code::PolicyChangeMidFrame,
                     "Renderer::setCullPolicy: cannot change policies while a "
                     "frame is in flight"};
    }
    if (!policy) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setCullPolicy: policy is null"};
    }

    std::unique_ptr<CullPolicy> previous = std::move(impl_->profile.cull);
    impl_->profile.cull = std::move(policy);
    auto validation = validateProfile(impl_->profile);
    if (!validation) {
        impl_->profile.cull = std::move(previous);
        return validation.error();
    }
    if (auto* gpu_cull =
            detail::asGpuCullBackendBinding(*impl_->profile.cull)) {
        if (impl_->gpu_driven == nullptr &&
            impl_->context->supportsCompute()) {
            impl_->gpu_driven =
                std::make_shared<detail::VulkanGpuDrivenBackend>(
                    *impl_->context, *impl_->pipeline_cache);
        }
        gpu_cull->setGpuDrivenBackend(impl_->gpu_driven);
    }
    return {};
}

Expected<void, Error> Renderer::setCommandPoolPolicy(
    std::unique_ptr<CommandPoolPolicy> policy) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setCommandPoolPolicy: renderer is empty"};
    }
    if (impl_->in_frame) {
        return Error{Error::Code::PolicyChangeMidFrame,
                     "Renderer::setCommandPoolPolicy: cannot change policies "
                     "while a frame is in flight"};
    }
    if (!policy) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setCommandPoolPolicy: policy is null"};
    }
    (void)impl_->context->waitIdle();
    for (size_t index = 0; index < impl_->command_pool_valid.size(); ++index) {
        if (impl_->command_pool_valid[index]) {
            impl_->profile.command_pool->release(
                impl_->command_pool_tokens[index]);
            impl_->command_pool_valid[index] = false;
        }
    }

    impl_->profile.command_pool = std::move(policy);
    if (auto* command_pool = detail::asVulkanCommandPoolPolicy(
            *impl_->profile.command_pool)) {
        if (!command_pool->initialize(impl_->context->device(),
                                      impl_->context->graphicsQueueFamily())) {
            std::fprintf(stderr,
                         "loom: Renderer::setCommandPoolPolicy: failed to "
                         "initialize the Vulkan command pool policy\n");
        }
    }
    return {};
}

Expected<void, Error> Renderer::setPresentPolicy(
    std::unique_ptr<PresentPolicy> policy) {
    if (impl_ == nullptr) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setPresentPolicy: renderer is empty"};
    }
    if (impl_->in_frame) {
        return Error{Error::Code::PolicyChangeMidFrame,
                     "Renderer::setPresentPolicy: cannot change policies while "
                     "a frame is in flight"};
    }
    if (!policy) {
        return Error{Error::Code::InvalidPolicyCombination,
                     "Renderer::setPresentPolicy: policy is null"};
    }
    impl_->profile.present = std::move(policy);
    impl_->context->setPresentMode(impl_->profile.present->preferredMode());
    impl_->context->requestRecreate();
    return {};
}

FrameContext Renderer::beginFrame() {
    if (impl_ == nullptr) {
        return FrameContext(nullptr);
    }

    Impl& self = *impl_;
    if (self.in_frame) {
        std::fprintf(stderr,
                     "loom: Renderer::beginFrame: a frame is already open\n");
        return FrameContext(nullptr);
    }

    const uint32_t width = self.window->width();
    const uint32_t height = self.window->height();
    if (width > 0 && height > 0 &&
        (width != self.context->extent().width ||
         height != self.context->extent().height ||
         self.context->recreatePending())) {
        auto recreated = self.context->recreate(width, height);
        if (!recreated) {
            std::fprintf(stderr, "loom: Renderer::beginFrame: %s\n",
                         recreated.error().message.c_str());
            return FrameContext(nullptr);
        }
        self.backend->onSwapchainRecreated();
    }

    self.slot = self.frame_index %
                detail::VulkanContext::kMaxFramesInFlight;
    if (self.frame_sync_valid[self.slot]) {
        self.profile.sync->waitForFrame(self.frame_syncs[self.slot]);
        self.profile.sync->destroyFrameSync(self.frame_syncs[self.slot]);
        self.frame_sync_valid[self.slot] = false;
    }

    if (self.command_pool_valid[self.slot]) {
        auto reset = self.profile.command_pool->reset(
            self.command_pool_tokens[self.slot],
            self.retire_value);
        if (!reset) {
            std::fprintf(stderr,
                         "loom: Renderer::beginFrame: command pool reset "
                         "failed: %s\n",
                         reset.error().message.c_str());
            (void)self.context->waitIdle();
            self.profile.command_pool->release(
                self.command_pool_tokens[self.slot]);
            self.command_pool_valid[self.slot] = false;
        }
    }

    if (!self.command_pool_valid[self.slot]) {
        auto token = self.profile.command_pool->acquire(self.frame_index);
        if (token) {
            self.command_pool_tokens[self.slot] = *token;
            self.command_pool_valid[self.slot] = true;
        } else {
            std::fprintf(stderr,
                         "loom: Renderer::beginFrame: command pool acquire "
                         "failed: %s\n",
                         token.error().message.c_str());
        }
    }

    VkFence wait_fence = VK_NULL_HANDLE;
    if (auto* sync = detail::asVulkanSyncPolicy(*self.profile.sync)) {
        wait_fence = sync->fenceForSlot(self.slot);
    }

    VkCommandPool command_pool = VK_NULL_HANDLE;
    VkCommandBuffer command_buffer = VK_NULL_HANDLE;
    if (self.command_pool_valid[self.slot]) {
        if (auto* command_pool_backend =
                detail::asVulkanCommandPoolPolicy(
                    *self.profile.command_pool)) {
            command_pool =
                command_pool_backend->pool(self.command_pool_tokens[self.slot]);
            command_buffer = command_pool_backend->commandBuffer(
                self.command_pool_tokens[self.slot]);
        }
    }

    auto image_index = self.context->beginFrame(
        self.slot, wait_fence, command_pool, command_buffer);
    if (!image_index) {
        std::fprintf(stderr, "loom: Renderer::beginFrame: %s\n",
                     image_index.error().message.c_str());
        return FrameContext(nullptr);
    }

    uint64_t timeline_value = static_cast<uint64_t>(self.frame_index) + 1;
    auto frame_sync =
        self.profile.sync->createFrameSync(static_cast<uint32_t>(self.slot));
    if (frame_sync) {
        self.frame_syncs[self.slot] = *frame_sync;
        self.frame_sync_valid[self.slot] = true;
        timeline_value = self.frame_syncs[self.slot].timeline_value;
    } else {
        std::fprintf(stderr, "loom: Renderer::beginFrame: %s\n",
                     frame_sync.error().message.c_str());
    }

    self.image_index = *image_index;
    self.backend->setFrameImage(self.image_index);
    ++self.frame_index;
    self.in_frame = true;
    self.frame_begun = true;

    const float elapsed = std::chrono::duration<float>(
                              std::chrono::steady_clock::now() -
                              self.start_time)
                              .count();
    const VkExtent2D frame_extent = self.context->extent();
    const float frame_aspect =
        frame_extent.height > 0
            ? static_cast<float>(frame_extent.width) /
                  static_cast<float>(frame_extent.height)
            : 1.0f;
    self.default_camera.setPerspective(45.0f, frame_aspect, 0.1f, 100.0f);
    self.frame_params =
        makeFrameParams(self.camera, self.default_camera, elapsed);

    self.active_command_buffer =
        std::make_unique<detail::VulkanCommandBuffer>(
            command_buffer != VK_NULL_HANDLE
                ? command_buffer
                : self.context->commandBuffer(self.slot),
            self.context->device(), self.pipeline_cache.get());

    ++self.retire_value;
    self.frame_state.timeline_value = timeline_value;
    self.frame_state.swapchain_image_index = self.image_index;
    self.frame_state.frame_index = self.frame_index;
    self.frame_state.elapsed_time = elapsed;
    self.frame_state.frame_params = &self.frame_params;
    self.frame_state.command_buffer = self.active_command_buffer.get();
    self.frame_state.deletion_queue =
        &self.resource_manager->deletionQueue();
    self.resource_manager->setCurrentRetireValue(self.retire_value);

    return detail::ResourceFactory::makeFrameContext(self.frame_state);
}

void Renderer::endFrame() {
    if (impl_ == nullptr) {
        return;
    }

    Impl& self = *impl_;
    if (!self.in_frame) {
        std::fprintf(stderr,
                     "loom: Renderer::endFrame: no frame is open\n");
        return;
    }

    if (self.frame_begun) {
        const FrameContext frame =
            detail::ResourceFactory::makeFrameContext(self.frame_state);

        std::vector<uint32_t> visible_indices;
        self.profile.cull->cull(self.items, frame, self.frame_params,
                                visible_indices);

        GpuCullResult gpu_cull;
        if (self.profile.cull->gpuResult(gpu_cull)) {
            self.graph.setIndirectDraw(gpu_cull.indirect_commands,
                                       gpu_cull.indirect_stride, true);
        } else {
            self.graph.setIndirectDraw({}, 0, false);
        }

        std::vector<RenderItem> visible_items;
        visible_items.reserve(visible_indices.size());
        for (uint32_t index : visible_indices) {
            if (index < self.items.size()) {
                visible_items.push_back(self.items[index]);
            }
        }

        bool needs_item_transforms = false;
        for (const RenderItem& item : visible_items) {
            if (item.material &&
                item.material.get()->itemTransformBinding() >= 0) {
                needs_item_transforms = true;
                break;
            }
        }

        if (needs_item_transforms) {
            if (!self.ensureItemTransformCapacity(
                    static_cast<uint32_t>(visible_items.size()))) {
                std::fprintf(stderr,
                             "loom: Renderer::endFrame: failed to allocate "
                             "per-item transform buffer\n");
                self.graph.setItemTransforms({});
            } else {
                auto* destination = static_cast<glm::mat4*>(
                    self.item_transform_allocation.mapped);
                for (size_t index = 0; index < visible_items.size(); ++index) {
                    destination[index] =
                        visible_items[index].world_transform;
                }

                EscapeHatch escape =
                    self.active_command_buffer->escapeHatch();
                auto native = reinterpret_cast<VkCommandBuffer>(
                    escape.command_buffer());
                if (native != VK_NULL_HANDLE) {
                    VkBufferMemoryBarrier barrier{};
                    barrier.sType =
                        VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
                    barrier.srcAccessMask = VK_ACCESS_HOST_WRITE_BIT;
                    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
                    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                    barrier.buffer =
                        self.item_transform_allocation.buffer;
                    barrier.offset = 0;
                    barrier.size = VK_WHOLE_SIZE;
                    vkCmdPipelineBarrier(
                        native, VK_PIPELINE_STAGE_HOST_BIT,
                        VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, 0, 0, nullptr,
                        1, &barrier, 0, nullptr);
                }

                BorrowedResource<Buffer> borrowed(
                    self.item_transform_token.get());
                BufferHandle transform_handle(borrowed);
                self.graph.setItemTransforms(transform_handle);
            }
        } else {
            self.graph.setItemTransforms({});
        }

        if (self.graph.compile()) {
            self.graph.execute(*self.active_command_buffer, self.frame_params,
                               visible_items);
        }

        self.backend->preparePresent(*self.active_command_buffer,
                                     self.image_index);

        VkSemaphore signal_timeline = VK_NULL_HANDLE;
        uint64_t signal_value = 0;
        if (self.frame_sync_valid[self.slot]) {
            signal_timeline = reinterpret_cast<VkSemaphore>(
                self.frame_syncs[self.slot].signal_semaphore);
            signal_value = self.frame_syncs[self.slot].timeline_value;
        }

        VkFence signal_fence = VK_NULL_HANDLE;
        if (auto* sync = detail::asVulkanSyncPolicy(*self.profile.sync)) {
            signal_fence = sync->fenceForSlot(self.slot);
        }

        VkCommandBuffer command_buffer = VK_NULL_HANDLE;
        if (self.command_pool_valid[self.slot]) {
            if (auto* command_pool =
                    detail::asVulkanCommandPoolPolicy(
                        *self.profile.command_pool)) {
                command_buffer = command_pool->commandBuffer(
                    self.command_pool_tokens[self.slot]);
            }
        }

        auto submitted = self.context->endFrame(
            self.slot, self.image_index, signal_timeline, signal_value,
            signal_fence, command_buffer);
        if (!submitted) {
            std::fprintf(stderr, "loom: Renderer::endFrame: %s\n",
                         submitted.error().message.c_str());
            if (auto* sync =
                    detail::asVulkanSyncPolicy(*self.profile.sync)) {
                sync->recoverSlot(self.slot);
            }
            if (self.frame_sync_valid[self.slot]) {
                self.profile.sync->destroyFrameSync(
                    self.frame_syncs[self.slot]);
                self.frame_sync_valid[self.slot] = false;
            }
        } else {
            if (self.frame_sync_valid[self.slot]) {
                (void)self.profile.sync->submitAndSignal(
                    self.frame_syncs[self.slot]);
            }
            if (self.command_pool_valid[self.slot]) {
                self.profile.command_pool->markSubmitted(
                    self.command_pool_tokens[self.slot],
                    self.retire_value);
            }
        }
        self.frame_begun = false;
    }

    const uint64_t retired_before =
        self.retire_value > 0 ? self.retire_value - 1 : 0;
    self.profile.lifetime->collectGarbage(
        self.resource_manager->deletionQueue(), retired_before);

    self.active_command_buffer.reset();
    self.items.clear();
    self.in_frame = false;
}

namespace detail {

std::shared_ptr<GpuDrivenBackend> rendererGpuDrivenBackend(
    Renderer& renderer) {
    if (renderer.impl_ == nullptr) {
        return nullptr;
    }
    return renderer.impl_->gpu_driven;
}

void rendererWaitIdle(Renderer& renderer) {
    if (renderer.impl_ != nullptr && renderer.impl_->context != nullptr) {
        (void)renderer.impl_->context->waitIdle();
    }
}

std::size_t rendererPolicyAllocationCount(Renderer& renderer) {
    if (renderer.impl_ == nullptr || renderer.impl_->context == nullptr) {
        return 0;
    }
    return renderer.impl_->context->policyAllocationCount();
}

bool rendererGpuAllocatorActive(Renderer& renderer) {
    return renderer.impl_ != nullptr &&
           renderer.impl_->profile.allocator != nullptr &&
           renderer.impl_->profile.allocator->supportsGpuAllocation();
}

}  // namespace detail

}  // namespace loom
