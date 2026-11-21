#pragma once

#include "GpuResourceLifetime.h"

#include <loom/BufferView.h>
#include <loom/CommandBuffer.h>
#include <loom/Error.h>
#include <loom/FrameContext.h>
#include <loom/Material.h>
#include <loom/MeshData.h>
#include <loom/QueryPool.h>
#include <loom/RecordedCommands.h>
#include <loom/ResourceDesc.h>
#include <loom/ResourceHandle.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace loom {

class ResourceManager;

namespace detail {

class VulkanContext;
class VulkanPipelineCache;

// Owns mesh/material/buffer/query/recorded-command creation. Renderer keeps
// the public facade; this service owns the Vulkan-facing implementation and
// the renderer-level GPU lifetime list.
class RendererResourceService {
public:
    RendererResourceService(
        std::shared_ptr<VulkanContext> context,
        std::shared_ptr<ResourceManager> resource_manager,
        std::shared_ptr<VulkanPipelineCache> pipeline_cache,
        std::vector<std::weak_ptr<GpuResourceLifetime>>& gpu_resources);

    Expected<MeshOwner, Error> createMesh(MeshData mesh_data);
    Expected<MaterialOwner, Error> createMaterial(MaterialDesc desc);
    Expected<BufferOwner, Error> createBuffer(
        const BufferDesc& desc, std::span<const std::byte> data);
    Expected<BufferOwner, Error> uploadBufferAsync(
        const BufferDesc& desc, std::span<const std::byte> data,
        uint64_t& token, void* signal_semaphore = nullptr);
    Expected<void, Error> updateBuffer(BufferHandle buffer,
                                       std::span<const std::byte> data,
                                       uint64_t offset);
    Expected<RecordedCommandsOwner, Error> createRecordedCommands();
    Expected<void, Error> recordCommands(
        RecordedCommandsHandle commands,
        const std::function<void(CommandBuffer&, const FrameParams&)>& record,
        const FrameParams& params);
    Expected<BufferViewOwner, Error> createBufferView(
        const BufferViewDesc& desc);
    Expected<QueryPoolOwner, Error> createQueryPool(
        const QueryPoolDesc& desc, bool pipeline_statistics_supported);
    Expected<std::vector<uint64_t>, Error> readQueryPool(QueryPoolHandle pool);

private:
    std::shared_ptr<VulkanContext>       context_;
    std::shared_ptr<ResourceManager>     resource_manager_;
    std::shared_ptr<VulkanPipelineCache> pipeline_cache_;
    std::vector<std::weak_ptr<GpuResourceLifetime>>& gpu_resources_;
};

}  // namespace detail
}  // namespace loom
