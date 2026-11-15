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
        case TextureFormat::R8_UNORM:
            return VK_FORMAT_R8_UNORM;
        case TextureFormat::RG8_UNORM:
            return VK_FORMAT_R8G8_UNORM;
        case TextureFormat::BGRA8_UNORM:
            return VK_FORMAT_B8G8R8A8_UNORM;
        case TextureFormat::BGRA8_SRGB:
            return VK_FORMAT_B8G8R8A8_SRGB;
        case TextureFormat::R16_FLOAT:
            return VK_FORMAT_R16_SFLOAT;
        case TextureFormat::RG16_FLOAT:
            return VK_FORMAT_R16G16_SFLOAT;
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
        case TextureFormat::R8_UNORM:
            return 1;
        case TextureFormat::RG8_UNORM:
            return 2;
        case TextureFormat::BGRA8_UNORM:
        case TextureFormat::BGRA8_SRGB:
            return 4;
        case TextureFormat::R16_FLOAT:
            return 2;
        case TextureFormat::RG16_FLOAT:
            return 4;
    }
    return 4;
}

DeviceCapabilities makeCapabilities(const detail::VulkanContext& context) {
    DeviceCapabilities capabilities;
    capabilities.dynamic_rendering = context.supportsDynamicRendering();
    capabilities.timeline_semaphore = context.supportsTimelineSemaphore();
    capabilities.compute = context.supportsCompute();
    capabilities.geometry_shader = context.supportsGeometryShader();
    capabilities.tessellation_shader = context.supportsTessellationShader();
    capabilities.multi_draw_indirect = context.supportsMultiDrawIndirect();
    capabilities.draw_indirect_first_instance =
        context.supportsDrawIndirectFirstInstance();
    capabilities.shader_draw_parameters =
        context.supportsShaderDrawParameters();
    capabilities.fill_mode_non_solid = context.supportsFillModeNonSolid();
    capabilities.multi_viewport = context.supportsMultiViewport();
    capabilities.wide_lines = context.supportsWideLines();
    capabilities.pipeline_statistics_query =
        context.supportsPipelineStatisticsQuery();
    capabilities.occlusion_query = context.supportsOcclusionQuery();
    capabilities.occlusion_query_precise =
        context.supportsPreciseOcclusionQuery();
    capabilities.timestamp_query = context.supportsGpuTimestamps();
    capabilities.sampler_anisotropy = context.supportsSamplerAnisotropy();
    capabilities.push_descriptor = context.supportsPushDescriptors();
    capabilities.subpass_input = !context.supportsDynamicRendering();
    capabilities.max_viewports = context.maxViewports();
    capabilities.max_color_attachments = context.maxColorAttachments();
    capabilities.max_sampler_anisotropy = context.maxSamplerAnisotropy();
    capabilities.max_line_width = context.maxLineWidth();
    return capabilities;
}

constexpr VkQueryPipelineStatisticFlags kPipelineStatisticsFlags =
    VK_QUERY_PIPELINE_STATISTIC_INPUT_ASSEMBLY_VERTICES_BIT |
    VK_QUERY_PIPELINE_STATISTIC_INPUT_ASSEMBLY_PRIMITIVES_BIT |
    VK_QUERY_PIPELINE_STATISTIC_VERTEX_SHADER_INVOCATIONS_BIT |
    VK_QUERY_PIPELINE_STATISTIC_FRAGMENT_SHADER_INVOCATIONS_BIT;

constexpr uint32_t kPipelineStatisticsValues = 4;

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
    static constexpr uint32_t kMaxTimedPasses = 32;

    Impl(Window* window_ref, Profile&& profile_ref)
        : window(window_ref),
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

        if (context != nullptr && pass_timestamp_pool != VK_NULL_HANDLE) {
            (void)context->waitIdle();
            vkDestroyQueryPool(context->device(), pass_timestamp_pool,
                               nullptr);
            pass_timestamp_pool = VK_NULL_HANDLE;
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

    void readPassTimings(uint32_t frame_slot) {
        if (context == nullptr || pass_timestamp_pool == VK_NULL_HANDLE) {
            return;
        }
        const std::vector<std::string>& names = pass_timing_names[frame_slot];
        if (names.empty()) {
            return;
        }

        const uint32_t base = frame_slot * kMaxTimedPasses * 2;
        const uint32_t query_count =
            static_cast<uint32_t>(names.size()) * 2;
        std::vector<uint64_t> values(query_count, 0);
        const VkResult result = vkGetQueryPoolResults(
            context->device(), pass_timestamp_pool, base, query_count,
            values.size() * sizeof(uint64_t), values.data(),
            sizeof(uint64_t), VK_QUERY_RESULT_64_BIT);
        if (result != VK_SUCCESS) {
            return;
        }

        pass_timings.clear();
        pass_timings.reserve(names.size());
        for (size_t index = 0; index < names.size(); ++index) {
            const uint64_t begin = values[index * 2];
            const uint64_t end = values[index * 2 + 1];
            GpuPassTiming timing;
            timing.name = names[index];
            if (end >= begin) {
                timing.seconds =
                    static_cast<float>(end - begin) * timestamp_period_ns *
                    1.0e-9f;
            }
            pass_timings.push_back(std::move(timing));
        }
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

    VkQueryPool                                          pass_timestamp_pool =
        VK_NULL_HANDLE;
    float                                                timestamp_period_ns = 0.0f;
    std::array<bool, detail::VulkanContext::kMaxFramesInFlight>
        pass_timing_valid{};
    std::array<std::vector<std::string>,
               detail::VulkanContext::kMaxFramesInFlight> pass_timing_names;
    std::vector<GpuPassTiming>                           pass_timings;

    Camera*                  camera = nullptr;
    Camera                   default_camera;
    DeviceCapabilities       capabilities;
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

    auto impl = std::make_unique<Impl>(&window, std::move(profile));
    impl->context = std::shared_ptr<detail::VulkanContext>(
        std::move(*context));
    impl->capabilities = makeCapabilities(*impl->context);
    if (impl->context->supportsGpuTimestamps()) {
        impl->timestamp_period_ns = impl->context->timestampPeriod();
        VkQueryPoolCreateInfo query_info{};
        query_info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        query_info.queryType = VK_QUERY_TYPE_TIMESTAMP;
        query_info.queryCount =
            detail::VulkanContext::kMaxFramesInFlight *
            Impl::kMaxTimedPasses * 2;
        if (vkCreateQueryPool(impl->context->device(), &query_info, nullptr,
                              &impl->pass_timestamp_pool) != VK_SUCCESS) {
            impl->pass_timestamp_pool = VK_NULL_HANDLE;
        }
    }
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
    impl->graph.setSubmitCapabilities(impl->context->supportsMultiDrawIndirect(),
                                      impl->context
                                          ->supportsDrawIndirectFirstInstance());
    addDefaultForwardPass(impl->graph);
    if (!impl->graph.compile()) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::create: failed to compile the default forward "
                     "pass"};
    }

    return Renderer(std::move(impl));
}

Expected<Renderer, Error> Renderer::createHeadless(uint32_t width,
                                                    uint32_t height,
                                                    Profile profile) {
    if (width == 0 || height == 0) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createHeadless: invalid extent"};
    }

    auto validation = validateProfile(profile);
    if (!validation) {
        return validation.error();
    }

    const PresentMode present_mode = profile.present->preferredMode();
    auto context = detail::VulkanContext::createHeadless(
        width, height, present_mode);
    if (!context) {
        return context.error();
    }

    auto impl = std::make_unique<Impl>(nullptr, std::move(profile));
    impl->context =
        std::shared_ptr<detail::VulkanContext>(std::move(*context));
    impl->capabilities = makeCapabilities(*impl->context);
    if (impl->context->supportsGpuTimestamps()) {
        impl->timestamp_period_ns = impl->context->timestampPeriod();
        VkQueryPoolCreateInfo query_info{};
        query_info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        query_info.queryType = VK_QUERY_TYPE_TIMESTAMP;
        query_info.queryCount =
            detail::VulkanContext::kMaxFramesInFlight *
            Impl::kMaxTimedPasses * 2;
        if (vkCreateQueryPool(impl->context->device(), &query_info, nullptr,
                              &impl->pass_timestamp_pool) != VK_SUCCESS) {
            impl->pass_timestamp_pool = VK_NULL_HANDLE;
        }
    }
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
            ? static_cast<float>(extent.width) /
                  static_cast<float>(extent.height)
            : 1.0f;
    impl->default_camera.setPerspective(45.0f, aspect, 0.1f, 100.0f);
    impl->default_camera.lookAt(glm::vec3(0.0f, 0.0f, 3.0f), glm::vec3(0.0f),
                                glm::vec3(0.0f, 1.0f, 0.0f));

    if (auto* sync = detail::asVulkanSyncPolicy(*impl->profile.sync)) {
        if (!sync->initialize(impl->context->device(),
                              detail::VulkanContext::kMaxFramesInFlight)) {
            std::fprintf(stderr,
                         "loom: Renderer::createHeadless: failed to "
                         "initialize the Vulkan sync policy; using CPU "
                         "timing\n");
        }
    }
    if (auto* command_pool =
            detail::asVulkanCommandPoolPolicy(*impl->profile.command_pool)) {
        if (!command_pool->initialize(impl->context->device(),
                                      impl->context->graphicsQueueFamily())) {
            std::fprintf(stderr,
                         "loom: Renderer::createHeadless: failed to "
                         "initialize the Vulkan command pool policy\n");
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
                         "loom: Renderer::createHeadless: no compute-capable "
                         "queue; GpuCullPolicy falls back to CPU frustum "
                         "culling\n");
        }
    }
    if (auto* gpu_cull =
            detail::asGpuCullBackendBinding(*impl->profile.cull)) {
        gpu_cull->setGpuDrivenBackend(impl->gpu_driven);
    }
    impl->backend->onSwapchainRecreated();
    impl->graph = detail::ResourceFactory::makeRenderGraph(
        *impl->profile.submit, impl->backend.get());
    impl->graph.setSubmitCapabilities(
        impl->context->supportsMultiDrawIndirect(),
        impl->context->supportsDrawIndirectFirstInstance());
    impl->graph.setRequireSwapchain(false);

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

    auto& stored_gpu =
        detail::ResourceFactory::materialGpuData(**material);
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

    TextureDesc resolved = desc;
    resolved.mip_levels = std::max(1u, desc.mip_levels);
    resolved.array_layers = std::max(1u, desc.array_layers);

    const uint64_t expected_bytes =
        static_cast<uint64_t>(resolved.width) * resolved.height *
        textureFormatBytes(resolved.format) * resolved.array_layers;
    if (pixels.size() != expected_bytes) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::createTexture: pixel data size does not match "
                     "the texture descriptor"};
    }

    const VkFormat format = toVulkanFormat(resolved.format);
    // Transfer source is needed for mip generation, blits, copies and
    // readbacks; transfer destination covers uploads and clears.
    VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT |
                              VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                              VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    auto image = impl_->context->createImage(
        resolved.width, resolved.height, 1, resolved.mip_levels,
        resolved.array_layers, format, usage);
    if (!image) {
        return image.error();
    }

    auto uploaded = impl_->context->uploadImage(
        *image, resolved.width, resolved.height, pixels,
        resolved.array_layers, resolved.mip_levels);
    if (!uploaded) {
        impl_->context->destroyImage(*image);
        return uploaded.error();
    }

    VkImageViewCreateInfo view_info{};
    view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image = image->image;
    view_info.viewType = resolved.array_layers > 1
                             ? VK_IMAGE_VIEW_TYPE_2D_ARRAY
                             : VK_IMAGE_VIEW_TYPE_2D;
    view_info.format = format;
    view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    view_info.subresourceRange.levelCount = resolved.mip_levels;
    view_info.subresourceRange.layerCount = resolved.array_layers;

    VkImageView view = VK_NULL_HANDLE;
    if (vkCreateImageView(impl_->context->device(), &view_info, nullptr,
                          &view) != VK_SUCCESS) {
        impl_->context->destroyImage(*image);
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createTexture: vkCreateImageView failed"};
    }

    auto texture = std::make_unique<Texture>("uploaded_texture");
    texture->setNativeView(reinterpret_cast<void*>(view));
    texture->setNativeImage(reinterpret_cast<void*>(image->image));
    texture->setDesc(resolved);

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

Expected<TextureOwner, Error> Renderer::copyTexture(TextureHandle source) {
    if (impl_ == nullptr || !source || source.get()->nativeImage() == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::copyTexture: source texture is empty"};
    }

    const TextureDesc desc = source.get()->desc();
    const VkFormat format = toVulkanFormat(desc.format);
    auto image = impl_->context->createImage(
        desc.width, desc.height, 1, desc.mip_levels, desc.array_layers, format,
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
            VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    if (!image) {
        return image.error();
    }

    VkImageViewCreateInfo view_info{};
    view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image = image->image;
    view_info.viewType = desc.array_layers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY
                                               : VK_IMAGE_VIEW_TYPE_2D;
    view_info.format = format;
    view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    view_info.subresourceRange.levelCount = desc.mip_levels;
    view_info.subresourceRange.layerCount = desc.array_layers;

    VkImageView view = VK_NULL_HANDLE;
    if (vkCreateImageView(impl_->context->device(), &view_info, nullptr,
                          &view) != VK_SUCCESS) {
        impl_->context->destroyImage(*image);
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::copyTexture: vkCreateImageView failed"};
    }

    auto texture = std::make_unique<Texture>("copied_texture");
    texture->setNativeView(reinterpret_cast<void*>(view));
    texture->setNativeImage(reinterpret_cast<void*>(image->image));
    texture->setDesc(desc);

    detail::ImageAllocation allocation = *image;
    std::weak_ptr<detail::VulkanContext> weak_context = impl_->context;
    texture->setDestroy([weak_context, allocation, view]() mutable {
        if (auto context = weak_context.lock()) {
            (void)context->waitIdle();
            vkDestroyImageView(context->device(), view, nullptr);
            context->destroyImage(allocation);
        }
    });

    TextureOwner owner = impl_->resource_manager->adopt(texture.release());
    auto copied = blitTexture(source, owner);
    if (!copied) {
        return copied.error();
    }
    return owner;
}

Expected<void, Error> Renderer::blitTexture(TextureHandle source,
                                            TextureHandle destination) {
    if (impl_ == nullptr || !source || !destination ||
        source.get()->nativeImage() == nullptr ||
        destination.get()->nativeImage() == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::blitTexture: texture is empty"};
    }

    const TextureDesc& src_desc = source.get()->desc();
    const TextureDesc& dst_desc = destination.get()->desc();
    if (src_desc.format != dst_desc.format ||
        src_desc.width != dst_desc.width ||
        src_desc.height != dst_desc.height ||
        src_desc.array_layers != dst_desc.array_layers ||
        src_desc.mip_levels != dst_desc.mip_levels) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::blitTexture: source and destination texture "
                     "descriptors do not match"};
    }

    const VkImage src_image =
        reinterpret_cast<VkImage>(source.get()->nativeImage());
    const VkImage dst_image =
        reinterpret_cast<VkImage>(destination.get()->nativeImage());
    return impl_->context->immediateSubmit([&](VkCommandBuffer command_buffer) {
        VkImageMemoryBarrier barriers[2]{};
        for (VkImageMemoryBarrier& barrier : barriers) {
            barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            barrier.subresourceRange.baseMipLevel = 0;
            barrier.subresourceRange.levelCount = src_desc.mip_levels;
            barrier.subresourceRange.baseArrayLayer = 0;
            barrier.subresourceRange.layerCount = src_desc.array_layers;
        }
        barriers[0].image = src_image;
        barriers[0].oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barriers[0].newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barriers[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        barriers[0].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        barriers[1].image = dst_image;
        barriers[1].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barriers[1].newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barriers[1].srcAccessMask = 0;
        barriers[1].dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(
            command_buffer, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 2,
            barriers);

        VkImageBlit blit{};
        blit.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        blit.srcSubresource.mipLevel = 0;
        blit.srcSubresource.baseArrayLayer = 0;
        blit.srcSubresource.layerCount = src_desc.array_layers;
        blit.srcOffsets[1] = {static_cast<int32_t>(src_desc.width),
                              static_cast<int32_t>(src_desc.height), 1};
        blit.dstSubresource = blit.srcSubresource;
        blit.dstOffsets[1] = blit.srcOffsets[1];
        vkCmdBlitImage(command_buffer, src_image,
                       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst_image,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit,
                       VK_FILTER_NEAREST);

        barriers[0].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barriers[0].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barriers[0].srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        barriers[0].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        barriers[1].oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barriers[1].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barriers[1].srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barriers[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(
            command_buffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr,
            2, barriers);
    });
}

Expected<void, Error> Renderer::clearTexture(TextureHandle texture,
                                             glm::vec4 color) {
    if (impl_ == nullptr || !texture ||
        texture.get()->nativeImage() == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::clearTexture: texture is empty"};
    }

    const TextureDesc& desc = texture.get()->desc();
    const VkImage image =
        reinterpret_cast<VkImage>(texture.get()->nativeImage());
    return impl_->context->immediateSubmit([&](VkCommandBuffer command_buffer) {
        VkImageMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = desc.mip_levels;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount = desc.array_layers;
        barrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(
            command_buffer, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1,
            &barrier);

        VkClearColorValue clear{};
        clear.float32[0] = color.r;
        clear.float32[1] = color.g;
        clear.float32[2] = color.b;
        clear.float32[3] = color.a;
        const VkImageSubresourceRange range = barrier.subresourceRange;
        vkCmdClearColorImage(command_buffer, image,
                             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clear, 1,
                             &range);

        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(
            command_buffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr,
            1, &barrier);
    });
}

Expected<std::vector<std::byte>, Error> Renderer::readTexture(
    TextureHandle texture) {
    if (impl_ == nullptr || !texture ||
        texture.get()->nativeImage() == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::readTexture: texture is empty"};
    }

    const TextureDesc& desc = texture.get()->desc();
    const uint64_t layer_bytes = static_cast<uint64_t>(desc.width) *
                                 desc.height *
                                 textureFormatBytes(desc.format);
    const uint64_t total_bytes = layer_bytes * desc.array_layers;
    auto staging = impl_->context->createMappedBuffer(
        total_bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    if (!staging) {
        return staging.error();
    }

    const VkImage image =
        reinterpret_cast<VkImage>(texture.get()->nativeImage());
    auto submitted =
        impl_->context->immediateSubmit([&](VkCommandBuffer command_buffer) {
            VkImageMemoryBarrier barrier{};
            barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = image;
            barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            barrier.subresourceRange.baseMipLevel = 0;
            barrier.subresourceRange.levelCount = 1;
            barrier.subresourceRange.baseArrayLayer = 0;
            barrier.subresourceRange.layerCount = desc.array_layers;
            barrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            barrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            vkCmdPipelineBarrier(
                command_buffer, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1,
                &barrier);

            std::vector<VkBufferImageCopy> regions;
            regions.reserve(desc.array_layers);
            for (uint32_t layer = 0; layer < desc.array_layers; ++layer) {
                VkBufferImageCopy region{};
                region.bufferOffset = layer * layer_bytes;
                region.imageSubresource.aspectMask =
                    VK_IMAGE_ASPECT_COLOR_BIT;
                region.imageSubresource.mipLevel = 0;
                region.imageSubresource.baseArrayLayer = layer;
                region.imageSubresource.layerCount = 1;
                region.imageExtent = {desc.width, desc.height, 1};
                regions.push_back(region);
            }
            vkCmdCopyImageToBuffer(
                command_buffer, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                staging->buffer, static_cast<uint32_t>(regions.size()),
                regions.data());

            barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(
                command_buffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0,
                nullptr, 1, &barrier);
        });

    std::vector<std::byte> pixels;
    if (submitted) {
        pixels.resize(static_cast<size_t>(total_bytes));
        std::memcpy(pixels.data(), staging->mapped,
                    static_cast<size_t>(total_bytes));
    }
    impl_->context->destroyBuffer(*staging);
    if (!submitted) {
        return submitted.error();
    }
    return pixels;
}

Expected<void, Error> Renderer::saveTexture(TextureHandle texture,
                                            const std::string& path) {
    if (impl_ == nullptr || !texture) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::saveTexture: texture is empty"};
    }
    const TextureDesc& desc = texture.get()->desc();
    if (desc.format != TextureFormat::RGBA8_UNORM &&
        desc.format != TextureFormat::RGBA8_SRGB) {
        return Error{Error::Code::NotImplemented,
                     "Renderer::saveTexture: only RGBA8 textures can be saved"};
    }

    auto pixels = readTexture(texture);
    if (!pixels) {
        return pixels.error();
    }

    std::FILE* file = std::fopen(path.c_str(), "wb");
    if (file == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::saveTexture: cannot open '" + path + "'"};
    }

    std::fprintf(file, "P6\n%u %u\n255\n", desc.width, desc.height);
    for (uint32_t layer = 0; layer < desc.array_layers; ++layer) {
        const uint64_t offset =
            static_cast<uint64_t>(layer) * desc.width * desc.height * 4;
        for (uint64_t pixel = 0;
             pixel < static_cast<uint64_t>(desc.width) * desc.height;
             ++pixel) {
            const std::byte* texel = pixels->data() + offset + pixel * 4;
            const std::byte rgb[3] = {texel[0], texel[1], texel[2]};
            std::fwrite(rgb, 1, 3, file);
        }
    }
    std::fclose(file);
    return {};
}

Expected<BufferOwner, Error> Renderer::createBuffer(
    const BufferDesc& desc, std::span<const std::byte> data) {
    if (impl_ == nullptr || impl_->context == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createBuffer: renderer is empty"};
    }
    if (desc.size_bytes == 0) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::createBuffer: buffer size is zero"};
    }
    if (data.size() > desc.size_bytes) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::createBuffer: initial data exceeds the buffer "
                     "size"};
    }

    const VkBufferUsageFlags usage =
        desc.usage_flags == 0 ? VK_BUFFER_USAGE_VERTEX_BUFFER_BIT
                              : static_cast<VkBufferUsageFlags>(
                                    desc.usage_flags);
    auto allocation =
        impl_->context->createMappedBuffer(desc.size_bytes, usage);
    if (!allocation) {
        return allocation.error();
    }
    if (!data.empty()) {
        std::memcpy(allocation->mapped, data.data(), data.size());
    }

    auto buffer = std::make_unique<Buffer>("uploaded_buffer");
    buffer->setNativeHandle(reinterpret_cast<void*>(allocation->buffer));
    buffer->setNativeMemory(reinterpret_cast<void*>(allocation->memory));
    buffer->setMappedData(allocation->mapped);
    buffer->setSizeBytes(allocation->size);

    detail::BufferAllocation stored = *allocation;
    std::weak_ptr<detail::VulkanContext> weak_context = impl_->context;
    buffer->setDestroy([weak_context, stored]() mutable {
        if (auto context = weak_context.lock()) {
            (void)context->waitIdle();
            context->destroyBuffer(stored);
        }
    });

    return impl_->resource_manager->adopt(buffer.release());
}

Expected<void, Error> Renderer::updateBuffer(BufferHandle buffer,
                                             std::span<const std::byte> data,
                                             uint64_t offset) {
    if (impl_ == nullptr || !buffer) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::updateBuffer: buffer is empty"};
    }
    if (buffer.get()->mappedData() == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::updateBuffer: buffer is not host visible"};
    }
    if (offset + data.size() > buffer.get()->sizeBytes()) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::updateBuffer: write exceeds the buffer size"};
    }
    if (!data.empty()) {
        auto* destination =
            static_cast<std::byte*>(buffer.get()->mappedData()) + offset;
        std::memcpy(destination, data.data(), data.size());
    }
    return {};
}

Expected<RecordedCommandsOwner, Error> Renderer::createRecordedCommands() {
    if (impl_ == nullptr || impl_->context == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createRecordedCommands: renderer is empty"};
    }

    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool_info.queueFamilyIndex = impl_->context->graphicsQueueFamily();

    VkCommandPool pool = VK_NULL_HANDLE;
    VkResult result = vkCreateCommandPool(
        impl_->context->device(), &pool_info, nullptr, &pool);
    if (result != VK_SUCCESS) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createRecordedCommands: vkCreateCommandPool "
                     "failed"};
    }

    VkCommandBufferAllocateInfo allocate_info{};
    allocate_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocate_info.commandPool = pool;
    allocate_info.level = VK_COMMAND_BUFFER_LEVEL_SECONDARY;
    allocate_info.commandBufferCount = 1;

    VkCommandBuffer buffer = VK_NULL_HANDLE;
    result = vkAllocateCommandBuffers(impl_->context->device(), &allocate_info,
                                      &buffer);
    if (result != VK_SUCCESS) {
        vkDestroyCommandPool(impl_->context->device(), pool, nullptr);
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createRecordedCommands: "
                     "vkAllocateCommandBuffers failed"};
    }

    auto commands = std::make_unique<RecordedCommands>("recorded_commands");
    commands->setNativeHandle(reinterpret_cast<void*>(buffer));

    std::weak_ptr<detail::VulkanContext> weak_context = impl_->context;
    commands->setDestroy([weak_context, pool]() {
        if (auto context = weak_context.lock()) {
            (void)context->waitIdle();
            vkDestroyCommandPool(context->device(), pool, nullptr);
        }
    });

    return impl_->resource_manager->adopt(commands.release());
}

Expected<void, Error> Renderer::recordCommands(
    RecordedCommandsHandle commands,
    const std::function<void(CommandBuffer&, const FrameParams&)>& record,
    const FrameParams& params) {
    if (impl_ == nullptr || impl_->context == nullptr || !commands ||
        commands.get()->nativeHandle() == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::recordCommands: command buffer is empty"};
    }

    VkCommandBuffer buffer =
        reinterpret_cast<VkCommandBuffer>(commands.get()->nativeHandle());
    const VkResult reset = vkResetCommandBuffer(buffer, 0);
    if (reset != VK_SUCCESS) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::recordCommands: vkResetCommandBuffer failed"};
    }

    VkCommandBufferInheritanceInfo inheritance{};
    inheritance.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO;

    VkCommandBufferBeginInfo begin_info{};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT;
    begin_info.pInheritanceInfo = &inheritance;
    const VkResult begin = vkBeginCommandBuffer(buffer, &begin_info);
    if (begin != VK_SUCCESS) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::recordCommands: vkBeginCommandBuffer failed"};
    }

    detail::VulkanCommandBuffer command_buffer(
        buffer, impl_->context->device(), impl_->pipeline_cache.get(),
        impl_->context->cmdPushDescriptorSet());
    record(command_buffer, params);

    const VkResult end = vkEndCommandBuffer(buffer);
    if (end != VK_SUCCESS) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::recordCommands: vkEndCommandBuffer failed"};
    }
    return {};
}

Expected<BufferViewOwner, Error> Renderer::createBufferView(
    const BufferViewDesc& desc) {
    if (impl_ == nullptr || impl_->context == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createBufferView: renderer is empty"};
    }
    if (!desc.buffer || desc.buffer.get()->nativeHandle() == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::createBufferView: buffer is empty"};
    }

    VkBufferViewCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO;
    create_info.buffer =
        reinterpret_cast<VkBuffer>(desc.buffer.get()->nativeHandle());
    create_info.format = toVulkanFormat(desc.format);
    create_info.offset = 0;
    create_info.range = VK_WHOLE_SIZE;

    VkBufferView view = VK_NULL_HANDLE;
    const VkResult result = vkCreateBufferView(
        impl_->context->device(), &create_info, nullptr, &view);
    if (result != VK_SUCCESS) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createBufferView: vkCreateBufferView failed"};
    }

    auto buffer_view = std::make_unique<BufferView>("buffer_view");
    buffer_view->setType(desc.type);
    buffer_view->setFormat(desc.format);
    buffer_view->setNativeHandle(reinterpret_cast<void*>(view));

    std::weak_ptr<detail::VulkanContext> weak_context = impl_->context;
    buffer_view->setDestroy([weak_context, view]() {
        if (auto context = weak_context.lock()) {
            (void)context->waitIdle();
            vkDestroyBufferView(context->device(), view, nullptr);
        }
    });

    return impl_->resource_manager->adopt(buffer_view.release());
}

Expected<QueryPoolOwner, Error> Renderer::createQueryPool(
    const QueryPoolDesc& desc) {
    if (impl_ == nullptr || impl_->context == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createQueryPool: renderer is empty"};
    }
    if (desc.count == 0) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::createQueryPool: count is zero"};
    }

    VkQueryPoolCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
    create_info.queryCount = desc.count;
    uint32_t values_per_query = 1;
    switch (desc.type) {
        case QueryType::Occlusion:
            create_info.queryType = VK_QUERY_TYPE_OCCLUSION;
            break;
        case QueryType::PipelineStatistics:
            if (!impl_->capabilities.pipeline_statistics_query) {
                return Error{Error::Code::VulkanCreationFailed,
                             "Renderer::createQueryPool: pipeline statistics "
                             "queries are not supported by the device"};
            }
            create_info.queryType = VK_QUERY_TYPE_PIPELINE_STATISTICS;
            create_info.pipelineStatistics = kPipelineStatisticsFlags;
            values_per_query = kPipelineStatisticsValues;
            break;
        default:
            return Error{Error::Code::InvalidAllocationRequest,
                         "Renderer::createQueryPool: unknown query type"};
    }

    VkQueryPool query_pool = VK_NULL_HANDLE;
    const VkResult result = vkCreateQueryPool(
        impl_->context->device(), &create_info, nullptr, &query_pool);
    if (result != VK_SUCCESS) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createQueryPool: vkCreateQueryPool failed"};
    }

    auto pool = std::make_unique<QueryPool>("query_pool");
    pool->setType(desc.type);
    pool->setCount(desc.count);
    pool->setValuesPerQuery(values_per_query);
    pool->setNativeHandle(reinterpret_cast<void*>(query_pool));

    std::weak_ptr<detail::VulkanContext> weak_context = impl_->context;
    pool->setDestroy([weak_context, query_pool]() {
        if (auto context = weak_context.lock()) {
            (void)context->waitIdle();
            vkDestroyQueryPool(context->device(), query_pool, nullptr);
        }
    });

    return impl_->resource_manager->adopt(pool.release());
}

Expected<std::vector<uint64_t>, Error> Renderer::readQueryPool(
    QueryPoolHandle pool) {
    if (impl_ == nullptr || !pool || impl_->context == nullptr ||
        pool.get()->nativeHandle() == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::readQueryPool: query pool is empty"};
    }
    const uint32_t count = pool.get()->count();
    const uint32_t values_per_query = pool.get()->valuesPerQuery();
    if (count == 0 || values_per_query == 0) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::readQueryPool: query pool has no queries"};
    }

    (void)impl_->context->waitIdle();
    std::vector<uint64_t> values(
        static_cast<size_t>(count) * values_per_query, 0);
    const VkResult result = vkGetQueryPoolResults(
        impl_->context->device(),
        reinterpret_cast<VkQueryPool>(pool.get()->nativeHandle()), 0, count,
        values.size() * sizeof(uint64_t), values.data(), sizeof(uint64_t),
        VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);
    if (result != VK_SUCCESS) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::readQueryPool: vkGetQueryPoolResults failed"};
    }
    return values;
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

const DeviceCapabilities& Renderer::capabilities() const noexcept {
    static const DeviceCapabilities empty{};
    return impl_ == nullptr ? empty : impl_->capabilities;
}

std::span<const GpuPassTiming> Renderer::gpuPassTimings() const noexcept {
    if (impl_ == nullptr) {
        return {};
    }
    return impl_->pass_timings;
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

void Renderer::drawInstanced(MeshHandle mesh, MaterialHandle material,
                             BufferHandle instance_buffer,
                             uint32_t instance_count,
                             const glm::mat4& world_transform) {
    if (impl_ == nullptr) {
        return;
    }

    RenderItem item;
    item.mesh = mesh;
    item.material = material;
    item.world_transform = world_transform;
    item.instance_buffer = instance_buffer;
    item.instance_count = instance_count;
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

    if (self.window != nullptr) {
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
                self.items.clear();
                return FrameContext(nullptr);
            }
            self.backend->onSwapchainRecreated();
        }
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
        self.items.clear();
        return FrameContext(nullptr);
    }

    if (self.pass_timestamp_pool != VK_NULL_HANDLE &&
        self.pass_timing_valid[self.slot]) {
        self.readPassTimings(self.slot);
        self.pass_timing_valid[self.slot] = false;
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
            self.context->device(), self.pipeline_cache.get(),
            self.context->cmdPushDescriptorSet());

    ++self.retire_value;
    self.frame_state.timeline_value = timeline_value;
    self.frame_state.swapchain_image_index = self.image_index;
    self.frame_state.frame_index = self.frame_index;
    self.frame_state.elapsed_time = elapsed;
    self.frame_state.frame_params = &self.frame_params;
    self.frame_state.command_buffer = self.active_command_buffer.get();
    self.frame_state.gpu_pass_timings = &self.pass_timings;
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
                        VK_PIPELINE_STAGE_VERTEX_SHADER_BIT |
                            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                        0, 0, nullptr, 1, &barrier, 0, nullptr);
                }

                BorrowedResource<Buffer> borrowed(
                    self.item_transform_token.get());
                BufferHandle transform_handle(borrowed);
                self.graph.setItemTransforms(transform_handle);
            }
        } else {
            self.graph.setItemTransforms({});
        }

        VkCommandBuffer timing_buffer = VK_NULL_HANDLE;
        uint32_t timing_base = 0;
        if (self.pass_timestamp_pool != VK_NULL_HANDLE) {
            EscapeHatch escape = self.active_command_buffer->escapeHatch();
            timing_buffer = reinterpret_cast<VkCommandBuffer>(
                escape.command_buffer());
        }
        if (timing_buffer != VK_NULL_HANDLE) {
            timing_base = self.slot * Impl::kMaxTimedPasses * 2;
            vkCmdResetQueryPool(timing_buffer, self.pass_timestamp_pool,
                                timing_base, Impl::kMaxTimedPasses * 2);
            self.pass_timing_names[self.slot].clear();
            self.graph.setPassTimingCallback(
                [&self, timing_buffer, timing_base](
                    uint32_t pass_index, const std::string& name,
                    bool begin) {
                    if (pass_index >= Impl::kMaxTimedPasses) {
                        return;
                    }
                    if (begin) {
                        std::vector<std::string>& names =
                            self.pass_timing_names[self.slot];
                        if (names.size() <= pass_index) {
                            names.resize(pass_index + 1);
                        }
                        names[pass_index] = name;
                        vkCmdWriteTimestamp(
                            timing_buffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                            self.pass_timestamp_pool,
                            timing_base + pass_index * 2);
                    } else {
                        vkCmdWriteTimestamp(
                            timing_buffer, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                            self.pass_timestamp_pool,
                            timing_base + pass_index * 2 + 1);
                    }
                });
        }

        if (self.graph.compile()) {
            self.graph.execute(*self.active_command_buffer, self.frame_params,
                               visible_items,
                               &self.resource_manager->deletionQueue());
        }
        self.graph.setPassTimingCallback({});
        if (timing_buffer != VK_NULL_HANDLE &&
            !self.pass_timing_names[self.slot].empty()) {
            self.pass_timing_valid[self.slot] = true;
        }

        if (!self.context->headless()) {
            self.backend->preparePresent(*self.active_command_buffer,
                                         self.image_index);
        }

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
    self.frame_state.command_buffer = nullptr;
    self.frame_state.deletion_queue = nullptr;
    self.frame_state.frame_params = nullptr;
    self.frame_state.gpu_pass_timings = nullptr;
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

bool rendererSupportsDrawIndirectFirstInstance(Renderer& renderer) {
    if (renderer.impl_ == nullptr || renderer.impl_->context == nullptr) {
        return false;
    }
    return renderer.impl_->context->supportsDrawIndirectFirstInstance();
}

}  // namespace detail

}  // namespace loom
