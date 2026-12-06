#include "RendererResourceService.h"

#include "GpuResourceLifetime.h"
#include "VulkanCommandBuffer.h"
#include "VulkanContext.h"
#include "VulkanConversions.h"
#include "VulkanMaterial.h"
#include "VulkanPipelineCache.h"

#include <loom/internal/Buffer.h>
#include <loom/internal/ResourceFactory.h>
#include <loom/internal/ResourceManager.h>

#include <array>
#include <cstring>
#include <functional>
#include <utility>
#include <vector>

namespace loom::detail {
namespace {

constexpr VkQueryPipelineStatisticFlags kPipelineStatisticsFlags =
    VK_QUERY_PIPELINE_STATISTIC_INPUT_ASSEMBLY_VERTICES_BIT |
    VK_QUERY_PIPELINE_STATISTIC_INPUT_ASSEMBLY_PRIMITIVES_BIT |
    VK_QUERY_PIPELINE_STATISTIC_VERTEX_SHADER_INVOCATIONS_BIT |
    VK_QUERY_PIPELINE_STATISTIC_FRAGMENT_SHADER_INVOCATIONS_BIT;

constexpr uint32_t kPipelineStatisticsValues = 4;

}  // namespace

RendererResourceService::RendererResourceService(
    std::shared_ptr<VulkanContext> context,
    std::shared_ptr<ResourceManager> resource_manager,
    std::shared_ptr<VulkanPipelineCache> pipeline_cache,
    std::vector<std::weak_ptr<GpuResourceLifetime>>& gpu_resources)
    : context_(std::move(context)),
      resource_manager_(std::move(resource_manager)),
      pipeline_cache_(std::move(pipeline_cache)),
      gpu_resources_(gpu_resources) {}

Expected<MeshOwner, Error> RendererResourceService::createMesh(
    MeshData mesh_data) {
    auto mesh = ResourceFactory::makeMesh(mesh_data);
    if (!mesh) {
        return mesh.error();
    }

    BufferAllocation vertex_buffer;
    BufferAllocation index_buffer;

    if (!mesh_data.vertex_data.empty()) {
        auto uploaded = context_->uploadBuffer(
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
        auto uploaded = context_->uploadBuffer(
            std::span<const std::byte>(
                index_bytes,
                mesh_data.indices.size() * sizeof(uint32_t)),
            VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
        if (!uploaded) {
            context_->destroyBuffer(vertex_buffer);
            return uploaded.error();
        }
        index_buffer = *uploaded;
    }

    MeshGpuData gpu;
    gpu.vertex_buffer = reinterpret_cast<void*>(vertex_buffer.buffer);
    gpu.index_buffer = reinterpret_cast<void*>(index_buffer.buffer);
    gpu.vertex_bytes = vertex_buffer.size;
    gpu.index_bytes = index_buffer.size;

    std::weak_ptr<VulkanContext> weak_context = context_;
    auto lifetime = std::make_shared<GpuResourceLifetime>();
    lifetime->destroy = [weak_context, vertex_buffer, index_buffer]() mutable {
        if (auto context = weak_context.lock()) {
            context->destroyBuffer(vertex_buffer);
            context->destroyBuffer(index_buffer);
        }
    };
    gpu.destroy = [lifetime]() { lifetime->release(); };
    gpu_resources_.push_back(lifetime);

    ResourceFactory::attachMeshGpuData(**mesh, std::move(gpu));
    return resource_manager_->adopt(mesh->release());
}

Expected<MaterialOwner, Error> RendererResourceService::createMaterial(
    MaterialDesc desc) {
    auto material = ResourceFactory::makeMaterial(desc);
    if (!material) {
        return material.error();
    }

    auto gpu = createVulkanMaterial(*context_, desc, context_);
    if (!gpu) {
        return gpu.error();
    }
    ResourceFactory::attachMaterialGpuData(**material, std::move(*gpu));

    auto& stored_gpu = ResourceFactory::materialGpuData(**material);
    std::function<void()> previous_destroy = stored_gpu.destroy;
    std::weak_ptr<VulkanPipelineCache> weak_cache = pipeline_cache_;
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
    gpu_resources_.push_back(lifetime);

    return resource_manager_->adopt(material->release());
}

Expected<BufferOwner, Error> RendererResourceService::createBuffer(
    const BufferDesc& desc, std::span<const std::byte> data) {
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
    auto allocation = context_->createMappedBuffer(desc.size_bytes, usage);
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

    BufferAllocation stored = *allocation;
    std::weak_ptr<VulkanContext> weak_context = context_;
    buffer->setDestroy([weak_context, stored]() mutable {
        if (auto context = weak_context.lock()) {
            context->destroyBuffer(stored);
        }
    });

    return resource_manager_->adopt(buffer.release());
}

Expected<BufferOwner, Error> RendererResourceService::uploadBufferAsync(
    const BufferDesc& desc, std::span<const std::byte> data,
    uint64_t& token, void* signal_semaphore) {
    token = 0;
    if (desc.size_bytes == 0) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::uploadBufferAsync: buffer size is zero"};
    }
    if (data.size() > desc.size_bytes) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::uploadBufferAsync: initial data exceeds the "
                     "buffer size"};
    }

    const VkBufferUsageFlags usage =
        (desc.usage_flags == 0
             ? VK_BUFFER_USAGE_VERTEX_BUFFER_BIT
             : static_cast<VkBufferUsageFlags>(desc.usage_flags)) |
        VK_BUFFER_USAGE_TRANSFER_DST_BIT;

    std::array<uint32_t, 2> families{
        context_->graphicsQueueFamily(), context_->transferQueueFamily()};
    std::span<const uint32_t> sharing(families);
    if (families[0] == families[1]) {
        sharing = std::span<const uint32_t>(families.data(), 1);
    }

    auto destination = context_->createBuffer(
        desc.size_bytes, usage,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, sharing);
    if (!destination) {
        return destination.error();
    }

    uint64_t submitted_token = 0;
    if (!data.empty()) {
        VkBuffer staging_buffer = VK_NULL_HANDLE;
        uint64_t staging_offset = 0;
        void* staging_mapped = nullptr;
        if (!context_->allocAsyncStaging(data.size(), staging_buffer,
                                         staging_offset, staging_mapped)) {
            context_->destroyBuffer(*destination);
            return Error{Error::Code::VulkanCreationFailed,
                         "Renderer::uploadBufferAsync: async staging allocation "
                         "failed"};
        }
        std::memcpy(staging_mapped, data.data(), data.size());

        const BufferAllocation target = *destination;
        auto submitted = context_->submitAsync(
            VulkanContext::AsyncQueue::Transfer,
            [staging_buffer, staging_offset, target,
             size = data.size()](VkCommandBuffer command_buffer) {
                VkBufferCopy copy{};
                copy.srcOffset = staging_offset;
                copy.size = static_cast<VkDeviceSize>(size);
                vkCmdCopyBuffer(command_buffer, staging_buffer, target.buffer, 1,
                                &copy);
                VkBufferMemoryBarrier barrier{};
                barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
                barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                barrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT;
                barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                barrier.buffer = target.buffer;
                barrier.offset = 0;
                barrier.size = VK_WHOLE_SIZE;
                vkCmdPipelineBarrier(
                    command_buffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 1,
                    &barrier, 0, nullptr);
            },
            {},
            reinterpret_cast<VkSemaphore>(signal_semaphore));
        if (!submitted) {
            context_->destroyBuffer(*destination);
            return submitted.error();
        }
        submitted_token = *submitted;
    }

    auto buffer = std::make_unique<Buffer>("uploaded_buffer_async");
    buffer->setNativeHandle(reinterpret_cast<void*>(destination->buffer));
    buffer->setNativeMemory(reinterpret_cast<void*>(destination->memory));
    buffer->setSizeBytes(destination->size);

    BufferAllocation stored = *destination;
    std::weak_ptr<VulkanContext> weak_context = context_;
    buffer->setDestroy([weak_context, stored, submitted_token]() mutable {
        if (auto context = weak_context.lock()) {
            if (submitted_token != 0) {
                (void)context->waitAsync(submitted_token);
            }
            context->destroyBuffer(stored);
        }
    });
    token = submitted_token;
    return resource_manager_->adopt(buffer.release());
}

Expected<void, Error> RendererResourceService::updateBuffer(
    BufferHandle buffer, std::span<const std::byte> data, uint64_t offset) {
    if (!buffer) {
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

Expected<RecordedCommandsOwner, Error>
RendererResourceService::createRecordedCommands() {
    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool_info.queueFamilyIndex = context_->graphicsQueueFamily();

    VkCommandPool pool = VK_NULL_HANDLE;
    VkResult result = vkCreateCommandPool(
        context_->device(), &pool_info, nullptr, &pool);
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
    result = vkAllocateCommandBuffers(context_->device(), &allocate_info,
                                      &buffer);
    if (result != VK_SUCCESS) {
        vkDestroyCommandPool(context_->device(), pool, nullptr);
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createRecordedCommands: "
                     "vkAllocateCommandBuffers failed"};
    }

    auto commands = std::make_unique<RecordedCommands>("recorded_commands");
    commands->setNativeHandle(reinterpret_cast<void*>(buffer));

    std::weak_ptr<VulkanContext> weak_context = context_;
    commands->setDestroy([weak_context, pool]() {
        if (auto context = weak_context.lock()) {
            vkDestroyCommandPool(context->device(), pool, nullptr);
        }
    });

    return resource_manager_->adopt(commands.release());
}

Expected<void, Error> RendererResourceService::recordCommands(
    RecordedCommandsHandle commands,
    const std::function<void(CommandBuffer&, const FrameParams&)>& record,
    const FrameParams& params) {
    if (!commands || commands.get()->nativeHandle() == nullptr) {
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

    VulkanCommandBuffer command_buffer(
        buffer, context_->device(), pipeline_cache_.get(),
        context_->cmdPushDescriptorSet(), context_->currentFrameSlot());
    record(command_buffer, params);

    const VkResult end = vkEndCommandBuffer(buffer);
    if (end != VK_SUCCESS) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::recordCommands: vkEndCommandBuffer failed"};
    }
    return {};
}

Expected<BufferViewOwner, Error> RendererResourceService::createBufferView(
    const BufferViewDesc& desc) {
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
        context_->device(), &create_info, nullptr, &view);
    if (result != VK_SUCCESS) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createBufferView: vkCreateBufferView failed"};
    }

    auto buffer_view = std::make_unique<BufferView>("buffer_view");
    buffer_view->setType(desc.type);
    buffer_view->setFormat(desc.format);
    buffer_view->setNativeHandle(reinterpret_cast<void*>(view));

    std::weak_ptr<VulkanContext> weak_context = context_;
    buffer_view->setDestroy([weak_context, view]() {
        if (auto context = weak_context.lock()) {
            vkDestroyBufferView(context->device(), view, nullptr);
        }
    });

    return resource_manager_->adopt(buffer_view.release());
}

Expected<QueryPoolOwner, Error> RendererResourceService::createQueryPool(
    const QueryPoolDesc& desc, bool pipeline_statistics_supported) {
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
            if (!pipeline_statistics_supported) {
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
        context_->device(), &create_info, nullptr, &query_pool);
    if (result != VK_SUCCESS) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::createQueryPool: vkCreateQueryPool failed"};
    }

    auto pool = std::make_unique<QueryPool>("query_pool");
    pool->setType(desc.type);
    pool->setCount(desc.count);
    pool->setValuesPerQuery(values_per_query);
    pool->setNativeHandle(reinterpret_cast<void*>(query_pool));

    std::weak_ptr<VulkanContext> weak_context = context_;
    pool->setDestroy([weak_context, query_pool]() {
        if (auto context = weak_context.lock()) {
            vkDestroyQueryPool(context->device(), query_pool, nullptr);
        }
    });

    return resource_manager_->adopt(pool.release());
}

Expected<std::vector<uint64_t>, Error>
RendererResourceService::readQueryPool(QueryPoolHandle pool) {
    if (!pool || pool.get()->nativeHandle() == nullptr) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::readQueryPool: query pool is empty"};
    }
    const uint32_t count = pool.get()->count();
    const uint32_t values_per_query = pool.get()->valuesPerQuery();
    if (count == 0 || values_per_query == 0) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "Renderer::readQueryPool: query pool has no queries"};
    }

    std::vector<uint64_t> values(
        static_cast<size_t>(count) * values_per_query, 0);
    const VkResult result = vkGetQueryPoolResults(
        context_->device(),
        reinterpret_cast<VkQueryPool>(pool.get()->nativeHandle()), 0, count,
        values.size() * sizeof(uint64_t), values.data(), sizeof(uint64_t),
        VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);
    if (result != VK_SUCCESS) {
        return Error{Error::Code::VulkanCreationFailed,
                     "Renderer::readQueryPool: vkGetQueryPoolResults failed"};
    }
    return values;
}

}  // namespace loom::detail
