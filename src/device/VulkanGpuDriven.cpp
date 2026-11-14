#include "VulkanGpuDriven.h"

#include "GpuCullShader.h"
#include "VulkanComputePipeline.h"
#include "VulkanContext.h"
#include "VulkanPipelineCache.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

namespace loom::detail {
namespace {

VkBufferMemoryBarrier bufferBarrier(VkBuffer buffer, VkAccessFlags src_access,
                                    VkAccessFlags dst_access) {
    VkBufferMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    barrier.srcAccessMask = src_access;
    barrier.dstAccessMask = dst_access;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.buffer = buffer;
    barrier.offset = 0;
    barrier.size = VK_WHOLE_SIZE;
    return barrier;
}

void hostToComputeBarrier(VkCommandBuffer command_buffer,
                          std::span<const BufferAllocation> allocations,
                          std::span<const VkAccessFlags> accesses) {
    std::vector<VkBufferMemoryBarrier> barriers;
    barriers.reserve(allocations.size());
    for (size_t index = 0; index < allocations.size(); ++index) {
        barriers.push_back(bufferBarrier(allocations[index].buffer,
                                         VK_ACCESS_HOST_WRITE_BIT,
                                         accesses[index]));
    }
    if (barriers.empty()) {
        return;
    }
    vkCmdPipelineBarrier(command_buffer, VK_PIPELINE_STAGE_HOST_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr,
                         static_cast<uint32_t>(barriers.size()),
                         barriers.data(), 0, nullptr);
}

}  // namespace

VulkanGpuDrivenBackend::VulkanGpuDrivenBackend(
    VulkanContext& context, VulkanPipelineCache& pipeline_cache) noexcept
    : context_(context),
      pipeline_cache_(pipeline_cache),
      use_first_instance_(context.supportsDrawIndirectFirstInstance()) {}

VulkanGpuDrivenBackend::~VulkanGpuDrivenBackend() {
    if (context_.device() != VK_NULL_HANDLE) {
        (void)context_.waitIdle();
    }
    for (FrameResources& resources : frames_) {
        destroyFrame(resources);
        resources.pipeline.reset();
    }
}

bool VulkanGpuDrivenBackend::ready() const noexcept {
    return context_.device() != VK_NULL_HANDLE;
}

void VulkanGpuDrivenBackend::destroyFrame(FrameResources& resources) noexcept {
    context_.destroyBuffer(resources.items);
    context_.destroyBuffer(resources.commands);
    context_.destroyBuffer(resources.planes);
    context_.destroyBuffer(resources.visible);
    context_.destroyBuffer(resources.counter);
    resources.commands_token.reset();
    resources.visible_token.reset();
    resources.capacity = 0;
    resources.frame = {};
}

bool VulkanGpuDrivenBackend::ensureCapacity(uint32_t slot,
                                            uint32_t item_count) {
    FrameResources& resources = frames_[slot];
    if (resources.capacity >= item_count &&
        resources.commands.buffer != VK_NULL_HANDLE) {
        return true;
    }

    destroyFrame(resources);
    const uint32_t capacity = std::max(item_count, 64u);

    auto items = context_.createMappedBuffer(
        static_cast<uint64_t>(capacity) * sizeof(CullItem),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    auto commands = context_.createMappedBuffer(
        static_cast<uint64_t>(capacity) * kIndirectStride,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
            VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT);
    auto planes = context_.createMappedBuffer(6 * sizeof(float) * 4,
                                              VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    auto visible = context_.createMappedBuffer(
        static_cast<uint64_t>(capacity) * sizeof(uint32_t),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    auto counter = context_.createMappedBuffer(
        sizeof(uint32_t), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);

    if (!items || !commands || !planes || !visible || !counter) {
        if (items) {
            context_.destroyBuffer(*items);
        }
        if (commands) {
            context_.destroyBuffer(*commands);
        }
        if (planes) {
            context_.destroyBuffer(*planes);
        }
        if (visible) {
            context_.destroyBuffer(*visible);
        }
        if (counter) {
            context_.destroyBuffer(*counter);
        }
        return false;
    }

    resources.items = *items;
    resources.commands = *commands;
    resources.planes = *planes;
    resources.visible = *visible;
    resources.counter = *counter;
    resources.capacity = capacity;

    resources.commands_token = std::make_unique<Buffer>("gpu_cull.commands");
    resources.commands_token->setNativeHandle(
        reinterpret_cast<void*>(resources.commands.buffer));
    resources.commands_token->setNativeMemory(
        reinterpret_cast<void*>(resources.commands.memory));
    resources.commands_token->setMappedData(resources.commands.mapped);
    resources.commands_token->setSizeBytes(
        static_cast<uint64_t>(resources.commands.size));

    resources.visible_token = std::make_unique<Buffer>("gpu_cull.visible");
    resources.visible_token->setNativeHandle(
        reinterpret_cast<void*>(resources.visible.buffer));
    resources.visible_token->setNativeMemory(
        reinterpret_cast<void*>(resources.visible.memory));
    resources.visible_token->setMappedData(resources.visible.mapped);
    resources.visible_token->setSizeBytes(
        static_cast<uint64_t>(resources.visible.size));

    BorrowedResource<Buffer> command_view(resources.commands_token.get());
    BorrowedResource<Buffer> visible_view(resources.visible_token.get());

    resources.frame = {};
    resources.frame.indirect_commands = BufferHandle(command_view);
    resources.frame.visible_indices = BufferHandle(visible_view);
    resources.frame.command_capacity = capacity;
    resources.frame.indirect_stride = kIndirectStride;

    writeDescriptors(slot);
    return true;
}

bool VulkanGpuDrivenBackend::ensurePipeline(uint32_t slot) {
    FrameResources& resources = frames_[slot];
    if (resources.pipeline != nullptr) {
        return true;
    }

    static const ComputeBinding kBindings[] = {
        {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
        {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
        {2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
        {3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
        {4, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER},
    };

    const auto* bytes = reinterpret_cast<const std::byte*>(kGpuCullShader);
    auto pipeline = VulkanComputePipeline::create(
        context_, std::span<const std::byte>(bytes, kGpuCullShaderSize),
        kBindings, pipeline_cache_);
    if (!pipeline) {
        return false;
    }
    resources.pipeline = std::move(*pipeline);
    writeDescriptors(slot);
    return true;
}

void VulkanGpuDrivenBackend::writeDescriptors(uint32_t slot) {
    FrameResources& resources = frames_[slot];
    if (resources.pipeline == nullptr ||
        resources.commands.buffer == VK_NULL_HANDLE) {
        return;
    }

    const ComputeBufferBinding buffers[] = {
        {0, resources.items.buffer, 0, VK_WHOLE_SIZE},
        {1, resources.commands.buffer, 0, VK_WHOLE_SIZE},
        {2, resources.planes.buffer, 0, VK_WHOLE_SIZE},
        {3, resources.visible.buffer, 0, VK_WHOLE_SIZE},
        {4, resources.counter.buffer, 0, VK_WHOLE_SIZE},
    };
    resources.pipeline->writeBuffers(buffers);
}

std::array<std::array<float, 4>, 6> VulkanGpuDrivenBackend::extractPlanes(
    const glm::mat4& clip) {
    auto row = [&clip](int index) {
        return std::array<float, 4>{clip[0][index], clip[1][index],
                                    clip[2][index], clip[3][index]};
    };
    const auto row0 = row(0);
    const auto row1 = row(1);
    const auto row2 = row(2);
    const auto row3 = row(3);

    std::array<std::array<float, 4>, 6> planes{};
    for (int component = 0; component < 4; ++component) {
        planes[0][component] = row3[component] + row0[component];
        planes[1][component] = row3[component] - row0[component];
        planes[2][component] = row3[component] + row1[component];
        planes[3][component] = row3[component] - row1[component];
        planes[4][component] = row2[component];
        planes[5][component] = row3[component] - row2[component];
    }
    return planes;
}

const GpuDrivenFrame& VulkanGpuDrivenBackend::recordCull(
    CommandBuffer& command_buffer, std::span<const RenderItem> items,
    const FrameParams& params, const FrameContext& frame) {
    invalid_ = {};
    last_valid_ = false;
    if (!ready() || items.empty()) {
        return invalid_;
    }

    // Renderer increments its frame index before exposing FrameContext, and
    // uses (frameIndex - 1) % kMaxFrames for the command-pool slot. Match it so
    // per-slot buffers are never rewritten while the GPU is still reading them.
    const uint32_t slot =
        (frame.frameIndex() + static_cast<uint32_t>(kMaxFrames) - 1) %
        static_cast<uint32_t>(kMaxFrames);
    if (!ensureCapacity(slot, static_cast<uint32_t>(items.size())) ||
        !ensurePipeline(slot)) {
        std::fprintf(stderr,
                     "loom: GpuCull: failed to create compute resources; "
                     "falling back to CPU culling\n");
        return invalid_;
    }

    FrameResources& resources = frames_[slot];

    if (resources.commands.mapped != nullptr) {
        std::memset(resources.commands.mapped, 0,
                    static_cast<size_t>(resources.capacity) *
                        kIndirectStride);
    }

    std::vector<uint32_t> run_lengths(items.size(), 0);
    const auto can_merge = [this](const RenderItem& first,
                                  const RenderItem& next) {
        if (!use_first_instance_ || !first.mesh || !next.mesh ||
            !first.material || !next.material) {
            return false;
        }
        if (first.instance_buffer || next.instance_buffer) {
            return false;
        }
        if (first.material.get()->itemTransformBinding() < 0) {
            return false;
        }
        if (first.mesh.get() != next.mesh.get() ||
            first.material.get() != next.material.get()) {
            return false;
        }
        return (first.mesh.get()->indexCount() > 0) ==
               (next.mesh.get()->indexCount() > 0);
    };
    for (size_t start = 0; start < items.size();) {
        size_t end = start + 1;
        if (use_first_instance_) {
            while (end < items.size() &&
                   can_merge(items[start], items[end])) {
                ++end;
            }
        }
        run_lengths[start] = static_cast<uint32_t>(end - start);
        start = end;
    }

    auto* item_data = static_cast<CullItem*>(resources.items.mapped);
    if (item_data != nullptr) {
        for (uint32_t index = 0; index < items.size(); ++index) {
            const RenderItem& item = items[index];
            CullItem& output = item_data[index];
            output = {};
            if (item.bounds.isValid()) {
                output.bounds_min[0] = item.bounds.min.x;
                output.bounds_min[1] = item.bounds.min.y;
                output.bounds_min[2] = item.bounds.min.z;
                output.bounds_max[0] = item.bounds.max.x;
                output.bounds_max[1] = item.bounds.max.y;
                output.bounds_max[2] = item.bounds.max.z;
            } else {
                output.always_visible = 1;
            }
            if (item.mesh) {
                output.index_count = static_cast<uint32_t>(
                    item.mesh.get()->indexCount());
                output.vertex_count = static_cast<uint32_t>(
                    item.mesh.get()->vertexCount());
            }
            if (run_lengths[index] != 0) {
                output.run_length = run_lengths[index];
                output.run_leader = 1;
            } else {
                output.run_length = 0;
                output.run_leader = 0;
            }
        }
    }

    auto* plane_data = static_cast<float*>(resources.planes.mapped);
    if (plane_data != nullptr) {
        const auto planes =
            extractPlanes(params.projection_matrix * params.view_matrix);
        std::memcpy(plane_data, planes.data(),
                    planes.size() * sizeof(planes[0]));
    }
    if (resources.counter.mapped != nullptr) {
        *static_cast<uint32_t*>(resources.counter.mapped) = 0;
    }

    EscapeHatch escape = command_buffer.escapeHatch();
    auto native = reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
    if (native == VK_NULL_HANDLE) {
        return invalid_;
    }

    const BufferAllocation allocations[] = {
        resources.items, resources.commands,  resources.planes,
        resources.visible, resources.counter,
    };
    const VkAccessFlags accesses[] = {
        VK_ACCESS_SHADER_READ_BIT,
        VK_ACCESS_SHADER_WRITE_BIT,
        VK_ACCESS_SHADER_READ_BIT,
        VK_ACCESS_SHADER_WRITE_BIT,
        VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT,
    };
    hostToComputeBarrier(
        native, std::span<const BufferAllocation>(allocations),
        std::span<const VkAccessFlags>(accesses));

    resources.pipeline->bind(native);
    const uint32_t item_count = static_cast<uint32_t>(items.size());
    const uint32_t push_constants[2] = {
        item_count, use_first_instance_ ? 1u : 0u};
    vkCmdPushConstants(native, resources.pipeline->layout(),
                       VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push_constants),
                       push_constants);
    const uint32_t group_count = (item_count + 63) / 64;
    resources.pipeline->dispatch(native, group_count);

    const VkBufferMemoryBarrier command_barrier = bufferBarrier(
        resources.commands.buffer, VK_ACCESS_SHADER_WRITE_BIT,
        VK_ACCESS_INDIRECT_COMMAND_READ_BIT);
    vkCmdPipelineBarrier(native, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT, 0, 0, nullptr, 1,
                         &command_barrier, 0, nullptr);

    resources.frame.valid = true;
    last_slot_ = slot;
    last_item_count_ = item_count;
    last_valid_ = true;
    return resources.frame;
}

bool VulkanGpuDrivenBackend::readbackCull(GpuDrivenReadback& result) {
    result = {};
    if (!ready() || !last_valid_) {
        return false;
    }
    if (!context_.waitIdle()) {
        return false;
    }

    const FrameResources& resources = frames_[last_slot_];
    const auto* commands =
        static_cast<const uint32_t*>(resources.commands.mapped);
    const auto* visible =
        static_cast<const uint32_t*>(resources.visible.mapped);
    const auto* counter = static_cast<const uint32_t*>(resources.counter.mapped);
    if (commands == nullptr || visible == nullptr || counter == nullptr) {
        return false;
    }

    result.commands = std::span<const uint32_t>(
        commands, static_cast<size_t>(resources.capacity) * 5u);
    result.visible_indices = std::span<const uint32_t>(
        visible, static_cast<size_t>(resources.capacity));
    result.visible_count = *counter;
    result.item_count = last_item_count_;
    result.indirect_stride = kIndirectStride;
    return true;
}

}  // namespace loom::detail
