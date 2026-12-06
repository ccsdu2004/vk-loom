#include <loom/Renderer.h>

#include <loom/BoundingBox.h>
#include <loom/Camera.h>
#include <loom/Window.h>
#include <loom/internal/Buffer.h>
#include <loom/internal/FrameContextState.h>
#include <loom/internal/ResourceFactory.h>
#include <loom/internal/ResourceManager.h>
#include <loom/internal/FrameDriver.h>
#include <loom/internal/RendererImpl.h>

#include "device/GpuResourceLifetime.h"
#include "device/RendererResourceService.h"
#include "device/TextureService.h"
#include "device/VulkanCommandBuffer.h"

#include <loom/internal/MaterialGpuData.h>

#include <mutex>
#include "device/VulkanContext.h"
#include "device/VulkanConversions.h"
#include "device/VulkanGraphBackend.h"
#include "device/VulkanMaterial.h"
#include "device/VulkanGpuDriven.h"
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
#include <thread>
#include <cstdio>
#include <functional>
#include <limits>
#include <utility>
#include <vector>

namespace loom {

Expected<MeshOwner, Error> Renderer::createMesh(MeshData mesh_data) {
    if (impl_ == nullptr || impl_->resource_service == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createMesh: renderer is empty"};
    }
    return impl_->resource_service->createMesh(std::move(mesh_data));
}

Expected<MaterialOwner, Error> Renderer::createMaterial(MaterialDesc desc) {
    if (impl_ == nullptr || impl_->resource_service == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createMaterial: renderer is empty"};
    }
    return impl_->resource_service->createMaterial(std::move(desc));
}

void Renderer::warmupPipeline(MaterialHandle material,
                              const VertexLayout& layout) {
    if (impl_ == nullptr || !material || impl_->pipeline_cache == nullptr ||
        impl_->context == nullptr) {
        return;
    }
    const Material& material_ref = *material.get();
    const detail::MaterialGpuData& gpu =
        detail::ResourceFactory::materialGpuData(material_ref);
    if (!gpu.bind_mutex || gpu.compute_shader != nullptr) {
        return;
    }
    const VkFormat color_format = impl_->context->swapchainFormat();
    if (color_format == VK_FORMAT_UNDEFINED) {
        return;
    }
    const VkFormat depth_format = detail::toVulkanFormat(DepthFormat::D32);
    const VkFormat color_formats[1] = {color_format};
    std::lock_guard<std::mutex> lock(*gpu.bind_mutex);
    (void)impl_->pipeline_cache->getOrCreate(
        gpu, layout, /*has_depth=*/true, depth_format,
        std::span<const VkFormat>(color_formats, 1),
        /*render_pass=*/VK_NULL_HANDLE, /*subpass_index=*/0,
        /*sample_count=*/1);
}

Expected<TextureOwner, Error> Renderer::createTexture(
    const TextureDesc& desc, std::span<const std::byte> pixels) {
    if (impl_ == nullptr || impl_->texture_service == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createTexture: renderer is empty"};
    }
    return impl_->texture_service->createTexture(desc, pixels);
}

Expected<TextureOwner, Error> Renderer::copyTexture(TextureHandle source) {
    if (impl_ == nullptr || impl_->texture_service == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::copyTexture: source texture is empty"};
    }
    return impl_->texture_service->copyTexture(source);
}

Expected<void, Error> Renderer::blitTexture(TextureHandle source,
                                            TextureHandle destination) {
    if (impl_ == nullptr || impl_->texture_service == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::blitTexture: texture is empty"};
    }
    return impl_->texture_service->blitTexture(source, destination);
}

Expected<void, Error> Renderer::clearTexture(TextureHandle texture,
                                             glm::vec4 color) {
    if (impl_ == nullptr || impl_->texture_service == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::clearTexture: texture is empty"};
    }
    return impl_->texture_service->clearTexture(texture, color);
}

Expected<std::vector<std::byte>, Error> Renderer::readTexture(
    TextureHandle texture) {
    if (impl_ == nullptr || impl_->texture_service == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::readTexture: texture is empty"};
    }
    return impl_->texture_service->readTexture(texture);
}

Expected<void, Error> Renderer::saveTexture(TextureHandle texture,
                                            const std::string& path) {
    if (impl_ == nullptr || impl_->texture_service == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::saveTexture: texture is empty"};
    }
    return impl_->texture_service->saveTexture(texture, path);
}

Expected<BufferOwner, Error> Renderer::createBuffer(
    const BufferDesc& desc, std::span<const std::byte> data) {
    if (impl_ == nullptr || impl_->resource_service == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createBuffer: renderer is empty"};
    }
    return impl_->resource_service->createBuffer(desc, data);
}

Expected<void, Error> Renderer::updateBuffer(BufferHandle buffer,
                                             std::span<const std::byte> data,
                                             uint64_t offset) {
    if (impl_ == nullptr || impl_->resource_service == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::updateBuffer: buffer is empty"};
    }
    return impl_->resource_service->updateBuffer(buffer, data, offset);
}

Expected<void, Error> Renderer::updateMaterialSamplers(
    MaterialHandle material, uint32_t binding,
    std::span<const SamplerDesc> samplers) {
    if (impl_ == nullptr || impl_->context == nullptr || !material) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Renderer::updateMaterialSamplers: invalid material"};
    }
    if (impl_->frame && impl_->frame->frameBegun()) {
        return Error{Error::Code::PolicyChangeMidFrame,
                     "Renderer::updateMaterialSamplers: call outside a frame"};
    }
    const uint32_t capacity = material.get()->samplerCapacity(binding);
    if (capacity == 0) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Renderer::updateMaterialSamplers: binding is not an "
                     "image view"};
    }
    if (samplers.size() > capacity) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Renderer::updateMaterialSamplers: sampler count exceeds "
                     "the binding capacity"};
    }

    auto& gpu = detail::ResourceFactory::materialGpuData(*material.get());
    if (!gpu.bind_mutex) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::updateMaterialSamplers: material has no GPU "
                     "state"};
    }
    std::lock_guard<std::mutex> bind_lock(*gpu.bind_mutex);
    detail::MaterialSampler* entry = nullptr;
    for (detail::MaterialSampler& candidate : gpu.samplers) {
        if (candidate.binding == binding) {
            entry = &candidate;
            break;
        }
    }
    if (entry == nullptr) {
        return Error{Error::Code::InvalidMaterialBinding,
                     "Renderer::updateMaterialSamplers: binding is not "
                     "initialized"};
    }

    std::vector<void*> created;
    created.reserve(samplers.size());
    for (const SamplerDesc& desc : samplers) {
        void* sampler = detail::createVulkanSampler(*impl_->context, desc);
        if (sampler == nullptr) {
            for (void* existing : created) {
                vkDestroySampler(impl_->context->device(),
                                 reinterpret_cast<VkSampler>(existing),
                                 nullptr);
            }
            return Error{Error::Code::VulkanCreationFailed,
                         "Renderer::updateMaterialSamplers: vkCreateSampler "
                         "failed"};
        }
        created.push_back(sampler);
    }

    if (!entry->element_samplers) {
        entry->element_samplers = std::make_shared<std::vector<void*>>();
    }
    (void)impl_->context->waitIdle();
    for (void* existing : *entry->element_samplers) {
        vkDestroySampler(impl_->context->device(),
                         reinterpret_cast<VkSampler>(existing), nullptr);
    }
    entry->element_samplers->assign(created.begin(), created.end());
    return {};
}

Expected<AsyncBufferUpload, Error> Renderer::uploadBufferAsync(
    const BufferDesc& desc, std::span<const std::byte> data) {
    if (impl_ == nullptr || impl_->resource_service == nullptr ||
        impl_->context == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::uploadBufferAsync: renderer is empty"};
    }
    VkSemaphore semaphore = impl_->context->acquireSemaphore();
    if (semaphore == VK_NULL_HANDLE) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::uploadBufferAsync: acquireSemaphore failed"};
    }
    uint64_t token = 0;
    auto buffer = impl_->resource_service->uploadBufferAsync(
        desc, data, token, semaphore);
    if (!buffer) {
        impl_->context->releaseSemaphore(semaphore);
        return buffer.error();
    }
    if (token != 0) {
        if (impl_->frame) { impl_->frame->addPendingUploadWait(semaphore, token); }
    } else {
        impl_->context->releaseSemaphore(semaphore);
    }
    return AsyncBufferUpload{std::move(*buffer), token};
}

Expected<AsyncTextureUpload, Error> Renderer::uploadTextureAsync(
    const TextureDesc& desc, std::span<const std::byte> pixels) {
    if (impl_ == nullptr || impl_->texture_service == nullptr ||
        impl_->context == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::uploadTextureAsync: renderer is empty"};
    }
    VkSemaphore semaphore = impl_->context->acquireSemaphore();
    if (semaphore == VK_NULL_HANDLE) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::uploadTextureAsync: acquireSemaphore failed"};
    }
    uint64_t token = 0;
    auto texture = impl_->texture_service->createTextureAsync(
        desc, pixels, token, semaphore);
    if (!texture) {
        impl_->context->releaseSemaphore(semaphore);
        return texture.error();
    }
    if (token != 0) {
        if (impl_->frame) { impl_->frame->addPendingUploadWait(semaphore, token); }
    } else {
        impl_->context->releaseSemaphore(semaphore);
    }
    return AsyncTextureUpload{std::move(*texture), token};
}

Expected<void, Error> Renderer::waitAsyncUpload(uint64_t token) {
    if (impl_ == nullptr || impl_->context == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::waitAsyncUpload: renderer is empty"};
    }
    if (token == 0) {
        return {};
    }
    auto waited = impl_->context->waitAsync(token);
    if (!waited &&
        waited.error().code == Error::Code::InvalidLifetimeToken) {
        // pollAsyncUploads() already reclaimed the completed job.
        return {};
    }
    return waited;
}

void Renderer::pollAsyncUploads() {
    if (impl_ != nullptr && impl_->context != nullptr) {
        impl_->context->pollAsync();
    }
}

Expected<uint64_t, Error> Renderer::enqueueAsyncCompute(
    const std::function<void(CommandBuffer&)>& record) {
    if (impl_ == nullptr || impl_->context == nullptr || impl_->pipeline_cache == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::enqueueAsyncCompute: renderer is empty"};
    }
    detail::VulkanContext* context = impl_->context.get();
    detail::VulkanPipelineCache* cache = impl_->pipeline_cache.get();
    return context->submitAsync(
        detail::VulkanContext::AsyncQueue::Compute,
        [record, context, cache](VkCommandBuffer command_buffer) {
            detail::VulkanCommandBuffer wrapper(
                command_buffer, context->device(), cache,
                context->cmdPushDescriptorSet());
            record(wrapper);
        });
}

Expected<void, Error> Renderer::waitAsyncCompute(uint64_t token) {
    if (impl_ == nullptr || impl_->context == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::waitAsyncCompute: renderer is empty"};
    }
    if (token == 0) {
        return {};
    }
    auto waited = impl_->context->waitAsync(token);
    if (!waited &&
        waited.error().code == Error::Code::InvalidLifetimeToken) {
        return {};
    }
    return waited;
}

Expected<RecordedCommandsOwner, Error> Renderer::createRecordedCommands() {
    if (impl_ == nullptr || impl_->resource_service == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createRecordedCommands: renderer is empty"};
    }
    return impl_->resource_service->createRecordedCommands();
}

Expected<void, Error> Renderer::recordCommands(
    RecordedCommandsHandle commands,
    const std::function<void(CommandBuffer&, const FrameParams&)>& record,
    const FrameParams& params) {
    if (impl_ == nullptr || impl_->resource_service == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::recordCommands: command buffer is empty"};
    }
    return impl_->resource_service->recordCommands(commands, record, params);
}

Expected<BufferViewOwner, Error> Renderer::createBufferView(
    const BufferViewDesc& desc) {
    if (impl_ == nullptr || impl_->resource_service == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createBufferView: renderer is empty"};
    }
    return impl_->resource_service->createBufferView(desc);
}

Expected<QueryPoolOwner, Error> Renderer::createQueryPool(
    const QueryPoolDesc& desc) {
    if (impl_ == nullptr || impl_->resource_service == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createQueryPool: renderer is empty"};
    }
    return impl_->resource_service->createQueryPool(
        desc, impl_->capabilities.pipeline_statistics_query);
}

Expected<std::vector<uint64_t>, Error> Renderer::readQueryPool(
    QueryPoolHandle pool) {
    if (impl_ == nullptr || impl_->resource_service == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::readQueryPool: query pool is empty"};
    }
    return impl_->resource_service->readQueryPool(pool);
}

}  // namespace loom
