#include <loom/Renderer.h>

#include <loom/BoundingBox.h>
#include <loom/Camera.h>
#include <loom/Window.h>
#include <loom/internal/FrameContextState.h>
#include <loom/internal/ResourceFactory.h>
#include <loom/internal/ResourceManager.h>

#include "device/VulkanCommandBuffer.h"
#include "device/VulkanContext.h"
#include "device/VulkanGraphBackend.h"
#include "device/VulkanMaterial.h"
#include "device/VulkanPipelineCache.h"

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

FrameParams makeFrameParams(const Camera* camera, float elapsed_time) {
    FrameParams params;
    if (camera != nullptr) {
        params.view_matrix = camera->view();
        params.projection_matrix = camera->projection();
        params.camera_position = camera->position();
    }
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
        if (context != nullptr) {
            (void)context->waitIdle();
        }
        if (resource_manager != nullptr) {
            resource_manager->deletionQueue().process(
                std::numeric_limits<uint64_t>::max());
        }
        for (const auto& resource : gpu_resources) {
            resource->release();
        }
        gpu_resources.clear();
    }

    Window*                          window = nullptr;
    Profile                          profile;
    std::shared_ptr<ResourceManager> resource_manager;
    std::shared_ptr<detail::VulkanContext> context;
    std::unique_ptr<detail::VulkanGraphBackend> backend;
    std::shared_ptr<detail::VulkanPipelineCache> pipeline_cache;
    std::vector<std::shared_ptr<GpuResourceLifetime>> gpu_resources;
    RenderGraph                      graph;
    std::unique_ptr<detail::VulkanCommandBuffer> active_command_buffer;

    Camera*                  camera = nullptr;
    std::vector<RenderItem>  items;
    detail::FrameContextState frame_state;
    FrameParams               frame_params;

    std::chrono::steady_clock::time_point start_time;
    uint32_t frame_index = 0;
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
    if (!impl->context->supportsDynamicRendering()) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::create: dynamic rendering is unavailable on "
                     "this device"};
    }
    impl->backend =
        std::make_unique<detail::VulkanGraphBackend>(*impl->context);
    impl->pipeline_cache =
        std::make_shared<detail::VulkanPipelineCache>(*impl->context);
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

void Renderer::setCamera(Camera* camera) noexcept {
    if (impl_ != nullptr) {
        impl_->camera = camera;
    }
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

    std::unique_ptr<SyncPolicy> previous = std::move(impl_->profile.sync);
    impl_->profile.sync = std::move(policy);
    auto validation = validateProfile(impl_->profile);
    if (!validation) {
        impl_->profile.sync = std::move(previous);
        return validation.error();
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
    impl_->profile.allocator = std::move(policy);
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
    impl_->profile.command_pool = std::move(policy);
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
    auto image_index = self.context->beginFrame(self.slot);
    if (!image_index) {
        std::fprintf(stderr, "loom: Renderer::beginFrame: %s\n",
                     image_index.error().message.c_str());
        return FrameContext(nullptr);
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
    self.frame_params = makeFrameParams(self.camera, elapsed);

    self.active_command_buffer =
        std::make_unique<detail::VulkanCommandBuffer>(
            self.context->commandBuffer(self.slot), self.context->device(),
            self.pipeline_cache.get());

    self.frame_state.timeline_value = self.frame_index;
    self.frame_state.swapchain_image_index = self.image_index;
    self.frame_state.frame_index = self.frame_index;
    self.frame_state.elapsed_time = elapsed;
    self.frame_state.command_buffer = self.active_command_buffer.get();
    self.frame_state.deletion_queue =
        &self.resource_manager->deletionQueue();
    self.resource_manager->setCurrentRetireValue(self.frame_index);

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

        std::vector<RenderItem> visible_items;
        visible_items.reserve(visible_indices.size());
        for (uint32_t index : visible_indices) {
            if (index < self.items.size()) {
                visible_items.push_back(self.items[index]);
            }
        }

        if (self.graph.compile()) {
            self.graph.execute(*self.active_command_buffer, self.frame_params,
                               visible_items);
        }

        self.backend->preparePresent(*self.active_command_buffer,
                                     self.image_index);

        auto submitted = self.context->endFrame(self.slot, self.image_index);
        if (!submitted) {
            std::fprintf(stderr, "loom: Renderer::endFrame: %s\n",
                         submitted.error().message.c_str());
        }
        self.frame_begun = false;
    }

    const uint64_t retired_before =
        self.frame_index > 0 ? self.frame_index - 1 : 0;
    self.profile.lifetime->collectGarbage(
        self.resource_manager->deletionQueue(), retired_before);

    self.active_command_buffer.reset();
    self.items.clear();
    self.in_frame = false;
}

}  // namespace loom
