#pragma once

#include <loom/RenderGraph.h>

#include <loom/Camera.h>
#include <loom/DeletionQueue.h>
#include <loom/internal/Buffer.h>
#include <loom/internal/FrameContextState.h>
#include <loom/internal/RenderGraphBackend.h>
#include <loom/internal/ResourceFactory.h>
#include <loom/internal/Texture.h>
#include <loom/policy/SubmitPolicy.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace loom {

namespace detail {

class GraphValidator {
public:
    static bool validate(RenderGraph::Impl& graph);
};

class PassExecutor {
public:
    static void execute(RenderGraph::Impl& graph,
                        CommandBuffer& command_buffer,
                        const FrameParams& params,
                        std::span<const RenderItem> items,
                        DeletionQueue* deletion_queue);
};

class GraphDiagnostics {
public:
    static std::string exportDot(const RenderGraph::Impl& graph);
    static std::string exportJson(const RenderGraph::Impl& graph);
};

}  // namespace detail

inline const void* graphResourcePointer(const ResourceHandle& resource) noexcept {
    if (const auto* texture = std::get_if<TextureHandle>(&resource)) {
        return texture->get();
    }
    if (const auto* buffer = std::get_if<BufferHandle>(&resource)) {
        return buffer->get();
    }
    return nullptr;
}

struct RenderGraph::Impl {
    enum class ResourceKind : uint8_t {
        Texture,
        Buffer,
    };

    struct ResourceRecord {
        std::string  name;
        ResourceKind kind = ResourceKind::Texture;
        void*        pointer = nullptr;
        bool         is_depth = false;
        bool         external = false;
        bool         backend_created = false;
        TextureDesc  texture_desc;
        DepthDesc    depth_desc;
        BufferDesc   buffer_desc;
    };

    struct Barrier {
        uint32_t                         pass = 0;
        uint32_t                         resource = 0;
        detail::GraphResourceUsage       before =
            detail::GraphResourceUsage::Undefined;
        detail::GraphResourceUsage       after =
            detail::GraphResourceUsage::Undefined;
    };

    struct Pass {
        std::string name;
        std::vector<uint32_t> reads;
        std::vector<uint32_t> writes;
        std::vector<uint32_t> read_writes;
        std::vector<uint32_t> storage_writes;
        std::vector<uint32_t> input_attachments;
        std::vector<uint32_t> dependencies;
        std::vector<uint32_t> dependents;

        struct Subpass {
            bool         write_swapchain = false;
            std::vector<uint32_t> colors;
            std::vector<uint32_t> inputs;
            LoadOp       color_load_op = LoadOp::Clear;
            LoadOp       depth_load_op = LoadOp::Clear;
            std::function<void(CommandBuffer&, const FrameParams&)> callback;
        };

        std::optional<Camera> camera;
        std::vector<MaterialHandle> submit_batches;
        std::function<void(CommandBuffer&, const FrameParams&)> callback;
        std::vector<Subpass> subpasses;
        LoadOp color_load_op = LoadOp::Clear;
        LoadOp depth_load_op = LoadOp::Clear;

        bool write_swapchain = false;
        bool compute_queue = false;
        bool has_undeclared_resource = false;
    };

    SubmitPolicy*                   submit_policy = nullptr;
    detail::RenderGraphBackend*     backend = nullptr;

    std::vector<Pass> passes;
    std::vector<ResourceRecord> resources;
    std::vector<std::unique_ptr<Texture>> textures;
    std::vector<std::unique_ptr<Buffer>> buffers;
    std::unordered_map<const void*, uint32_t> resource_ids;

    std::vector<uint32_t> execution_order;
    std::vector<Barrier>  barriers;
    BufferHandle          indirect_commands;
    uint32_t              indirect_stride = 0;
    bool                  indirect_enabled = false;
    BufferHandle          item_transforms;
    RenderGraph::PassTimingCallback pass_timing;
    RenderGraph::AsyncSubmitter    async_submitter;
    bool                  supports_multi_draw_indirect = true;
    bool                  supports_draw_indirect_first_instance = true;
    bool                  compiled = false;
    bool                  require_swapchain = true;
    std::string           last_error;

    ~Impl() {
        destroyBackendResources();
    }

    uint32_t createTexture(std::string_view name, TextureDesc desc) {
        auto texture = std::make_unique<Texture>(std::string(name));
        Texture* raw = texture.get();
        textures.push_back(std::move(texture));

        ResourceRecord record;
        record.name = std::string(name);
        record.kind = ResourceKind::Texture;
        record.pointer = raw;
        record.texture_desc = desc;

        const uint32_t id = static_cast<uint32_t>(resources.size());
        resources.push_back(std::move(record));
        resource_ids[raw] = id;
        return id;
    }

    uint32_t createDepth(std::string_view name, DepthDesc desc) {
        auto texture = std::make_unique<Texture>(std::string(name));
        Texture* raw = texture.get();
        textures.push_back(std::move(texture));

        ResourceRecord record;
        record.name = std::string(name);
        record.kind = ResourceKind::Texture;
        record.pointer = raw;
        record.is_depth = true;
        record.depth_desc = desc;

        const uint32_t id = static_cast<uint32_t>(resources.size());
        resources.push_back(std::move(record));
        resource_ids[raw] = id;
        return id;
    }

    uint32_t createBuffer(std::string_view name, BufferDesc desc) {
        auto buffer = std::make_unique<Buffer>(std::string(name));
        Buffer* raw = buffer.get();
        buffers.push_back(std::move(buffer));

        ResourceRecord record;
        record.name = std::string(name);
        record.kind = ResourceKind::Buffer;
        record.pointer = raw;
        record.buffer_desc = desc;

        const uint32_t id = static_cast<uint32_t>(resources.size());
        resources.push_back(std::move(record));
        resource_ids[raw] = id;
        return id;
    }

    uint32_t importTexture(std::string_view name, TextureHandle texture) {
        Texture* raw = texture.get();
        if (raw == nullptr) {
            return kInvalidResource;
        }
        const auto existing = resource_ids.find(raw);
        if (existing != resource_ids.end()) {
            return existing->second;
        }

        ResourceRecord record;
        record.name = std::string(name);
        record.kind = ResourceKind::Texture;
        record.pointer = raw;
        record.external = true;
        record.texture_desc = raw->desc();

        const uint32_t id = static_cast<uint32_t>(resources.size());
        resources.push_back(std::move(record));
        resource_ids[raw] = id;
        return id;
    }

    uint32_t importBuffer(std::string_view name, BufferHandle buffer) {
        Buffer* raw = buffer.get();
        if (raw == nullptr) {
            return kInvalidResource;
        }
        const auto existing = resource_ids.find(raw);
        if (existing != resource_ids.end()) {
            return existing->second;
        }

        ResourceRecord record;
        record.name = std::string(name);
        record.kind = ResourceKind::Buffer;
        record.pointer = raw;
        record.external = true;
        record.buffer_desc.size_bytes = raw->sizeBytes();

        const uint32_t id = static_cast<uint32_t>(resources.size());
        resources.push_back(std::move(record));
        resource_ids[raw] = id;
        return id;
    }

    uint32_t resolve(const ResourceHandle& resource) const {
        const auto found = resource_ids.find(graphResourcePointer(resource));
        return found == resource_ids.end() ? kInvalidResource : found->second;
    }

    void recordAccess(uint32_t pass_index, const ResourceHandle& resource,
                      std::vector<uint32_t> Pass::*write_list,
                      std::vector<uint32_t> Pass::*read_list) {
        Pass& pass = passes[pass_index];
        const uint32_t id = resolve(resource);
        if (id == kInvalidResource) {
            pass.has_undeclared_resource = true;
            return;
        }
        if (write_list != nullptr) {
            (pass.*write_list).push_back(id);
        }
        if (read_list != nullptr) {
            (pass.*read_list).push_back(id);
        }
    }

    static constexpr uint32_t kInvalidResource =
        std::numeric_limits<uint32_t>::max();

    std::pair<int, int> resourceLifetime(uint32_t resource) const {
        int first_use = -1;
        int last_use = -1;
        for (uint32_t pass_index = 0; pass_index < passes.size(); ++pass_index) {
            const Pass& pass = passes[pass_index];
            const bool used =
                std::find(pass.reads.begin(), pass.reads.end(), resource) !=
                    pass.reads.end() ||
                std::find(pass.writes.begin(), pass.writes.end(), resource) !=
                    pass.writes.end() ||
                std::find(pass.read_writes.begin(), pass.read_writes.end(),
                          resource) != pass.read_writes.end() ||
                std::find(pass.storage_writes.begin(),
                          pass.storage_writes.end(),
                          resource) != pass.storage_writes.end();
            if (used) {
                if (first_use < 0) {
                    first_use = static_cast<int>(pass_index);
                }
                last_use = static_cast<int>(pass_index);
            }
        }
        return {first_use, last_use};
    }

    detail::GraphResourceUsage readUsage(
        const ResourceRecord& resource) const noexcept {
        if (resource.kind == ResourceKind::Buffer) {
            return detail::GraphResourceUsage::ShaderRead;
        }
        return detail::GraphResourceUsage::Sampled;
    }

    detail::GraphResourceUsage writeUsage(
        const ResourceRecord& resource) const noexcept {
        if (resource.kind == ResourceKind::Buffer) {
            return detail::GraphResourceUsage::ShaderWrite;
        }
        if (resource.is_depth) {
            return detail::GraphResourceUsage::DepthAttachment;
        }
        return detail::GraphResourceUsage::ColorAttachment;
    }

    detail::GraphResourceUsage readWriteUsage(
        const ResourceRecord& resource) const noexcept {
        if (resource.kind == ResourceKind::Buffer) {
            return detail::GraphResourceUsage::ShaderReadWrite;
        }
        if (resource.is_depth) {
            return detail::GraphResourceUsage::DepthAttachment;
        }
        return detail::GraphResourceUsage::ShaderReadWrite;
    }

    static bool isWriteUsage(
        detail::GraphResourceUsage usage) noexcept {
        return usage == detail::GraphResourceUsage::ColorAttachment ||
               usage == detail::GraphResourceUsage::DepthAttachment ||
               usage == detail::GraphResourceUsage::ShaderWrite ||
               usage == detail::GraphResourceUsage::ShaderReadWrite ||
               usage == detail::GraphResourceUsage::TransferDst;
    }

    bool prepareBackendResources() {
        if (backend == nullptr) {
            return true;
        }
        for (ResourceRecord& resource : resources) {
            if (resource.backend_created) {
                continue;
            }
            bool created = false;
            if (resource.kind == ResourceKind::Buffer) {
                created = resource.external
                              ? backend->importBuffer(resource.pointer)
                              : backend->createBuffer(resource.pointer,
                                                      resource.buffer_desc);
            } else if (resource.is_depth) {
                created = backend->createDepth(resource.pointer,
                                               resource.depth_desc);
            } else {
                created = resource.external
                              ? backend->importTexture(resource.pointer)
                              : backend->createTexture(resource.pointer,
                                                       resource.texture_desc);
            }
            if (!created) {
                std::fprintf(stderr,
                             "loom: RenderGraph::compile: backend failed to "
                             "create resource '%s'\n",
                             resource.name.c_str());
                return false;
            }
            resource.backend_created = true;
        }
        return true;
    }

    void destroyBackendResources() noexcept {
        if (backend == nullptr) {
            return;
        }
        for (ResourceRecord& resource : resources) {
            if (!resource.backend_created) {
                continue;
            }
            if (resource.kind == ResourceKind::Buffer) {
                backend->destroyBuffer(resource.pointer);
            } else {
                backend->destroyTexture(resource.pointer);
            }
            resource.backend_created = false;
        }
    }

    void planBarriers() {
        barriers.clear();
        if (resources.empty()) {
            return;
        }

        std::vector<detail::GraphResourceUsage> last_usage(
            resources.size(), detail::GraphResourceUsage::Undefined);
        std::vector<bool> last_write(resources.size(), false);
        if (backend != nullptr) {
            for (uint32_t index = 0; index < resources.size(); ++index) {
                const ResourceRecord& resource = resources[index];
                last_usage[index] = backend->lastUsage(
                    resource.pointer,
                    resource.kind == ResourceKind::Buffer);
                last_write[index] = isWriteUsage(last_usage[index]);
            }
        }

        for (uint32_t pass_index : execution_order) {
            const Pass& pass = passes[pass_index];
            std::vector<detail::GraphResourceUsage> usage(
                resources.size(), detail::GraphResourceUsage::Undefined);
            std::vector<bool> reads(resources.size(), false);
            std::vector<bool> writes(resources.size(), false);

            for (uint32_t resource : pass.writes) {
                usage[resource] = writeUsage(resources[resource]);
                writes[resource] = true;
            }
            for (uint32_t resource : pass.read_writes) {
                if (usage[resource] ==
                        detail::GraphResourceUsage::Undefined ||
                    usage[resource] ==
                        detail::GraphResourceUsage::ShaderWrite) {
                    usage[resource] = readWriteUsage(resources[resource]);
                }
                reads[resource] = true;
                writes[resource] = true;
            }
            for (uint32_t resource : pass.storage_writes) {
                if (usage[resource] ==
                    detail::GraphResourceUsage::Undefined) {
                    usage[resource] = detail::GraphResourceUsage::ShaderWrite;
                }
                writes[resource] = true;
            }
            for (uint32_t resource : pass.reads) {
                reads[resource] = true;
                if (usage[resource] ==
                    detail::GraphResourceUsage::Undefined) {
                    usage[resource] = readUsage(resources[resource]);
                } else if (usage[resource] ==
                           detail::GraphResourceUsage::ShaderWrite) {
                    usage[resource] =
                        detail::GraphResourceUsage::ShaderReadWrite;
                }
            }
            for (uint32_t resource : pass.input_attachments) {
                reads[resource] = true;
                if (usage[resource] ==
                    detail::GraphResourceUsage::Undefined) {
                    usage[resource] =
                        detail::GraphResourceUsage::InputAttachment;
                } else if (usage[resource] ==
                           detail::GraphResourceUsage::ShaderWrite) {
                    usage[resource] =
                        detail::GraphResourceUsage::ShaderReadWrite;
                }
            }

            for (uint32_t resource = 0; resource < resources.size();
                 ++resource) {
                const detail::GraphResourceUsage current = usage[resource];
                if (current == detail::GraphResourceUsage::Undefined) {
                    continue;
                }
                // A barrier is required on any usage/layout change, and also
                // when access hazards exist even with an unchanged usage:
                // WAW/RAW after a write, WAR after a read.
                const bool after_write_hazard =
                    last_write[resource] &&
                    (reads[resource] || writes[resource]);
                const bool after_read_hazard =
                    !last_write[resource] && writes[resource];
                if (current == last_usage[resource] &&
                    !after_write_hazard && !after_read_hazard) {
                    continue;
                }
                barriers.push_back(
                    Barrier{pass_index, resource, last_usage[resource], current});
                last_usage[resource] = current;
                last_write[resource] = writes[resource] || isWriteUsage(current);
            }
        }
    }

    void clear() {
        destroyBackendResources();
        passes.clear();
        resources.clear();
        textures.clear();
        buffers.clear();
        resource_ids.clear();
        execution_order.clear();
        barriers.clear();
        indirect_commands = {};
        indirect_stride = 0;
        indirect_enabled = false;
        item_transforms = {};
        compiled = false;
    }
};


}  // namespace loom
