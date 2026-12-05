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
    static bool rebuildStructure(RenderGraph::Impl& graph);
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
        struct Resolve {
            uint32_t source = ~0u;
            uint32_t target = ~0u;
            bool     target_swapchain = false;
            bool     depth = false;
            DepthResolveMode mode = DepthResolveMode::Average;
        };

        std::string name;
        std::vector<uint32_t> reads;
        std::vector<uint32_t> writes;
        std::vector<uint32_t> read_writes;
        std::vector<uint32_t> cross_frame_reads;
        std::vector<uint32_t> storage_writes;
        std::vector<uint32_t> input_attachments;
        std::vector<uint32_t> dependencies;
        std::vector<uint32_t> dependents;
        std::vector<Resolve>  resolves;

        struct Subpass {
            bool         write_swapchain = false;
            std::vector<uint32_t> colors;
            std::vector<uint32_t> inputs;
            uint32_t     resolve_color = ~0u;
            uint32_t     resolve_depth = ~0u;
            DepthResolveMode depth_resolve_mode = DepthResolveMode::Average;
            LoadOp       color_load_op = LoadOp::Clear;
            LoadOp       depth_load_op = LoadOp::Clear;
            std::function<void(CommandBuffer&, const FrameParams&)> callback;
        };

        // Render state derived from the pass declarations. Built once when the
        // graph structure changes so execute() does not rebuild attachment
        // lists or subpass descriptors every frame.
        struct RenderInfo {
            std::vector<const void*> color_attachments;
            std::vector<const void*> input_attachments;
            const void*              depth_attachment = nullptr;
            bool                     needs_multi_pass = false;
            detail::SubpassBeginInfo single_pass_info;
            std::vector<detail::SubpassBeginInfo> subpass_infos;
            bool                     has_resolve = false;
            bool                     resolve_swapchain = false;
            const void*              resolve_source = nullptr;
            const void*              resolve_target = nullptr;
            bool                     has_depth_resolve = false;
            const void*              depth_resolve_source = nullptr;
            const void*              depth_resolve_target = nullptr;
            DepthResolveMode         depth_resolve_mode = DepthResolveMode::Average;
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
        // Disabled passes keep their resources and dependencies but are skipped
        // by execute() and planBarriers().
        bool enabled = true;

        RenderInfo render_info;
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
    // Barrier storage is contiguous per pass because planBarriers() emits them
    // in execution order. Ranges avoid a per-pass scan of the barrier list.
    std::vector<std::pair<uint32_t, uint32_t>> barrier_ranges;
    // Reusable scratch for planBarriers(); avoids per-pass heap allocation.
    std::vector<detail::GraphResourceUsage> barrier_last_usage;
    std::vector<uint8_t>                    barrier_last_write;
    std::vector<detail::GraphResourceUsage> barrier_usage;
    std::vector<uint8_t>                    barrier_reads;
    std::vector<uint8_t>                    barrier_writes;
    BufferHandle          indirect_commands;
    uint32_t              indirect_stride = 0;
    bool                  indirect_enabled = false;
    BufferHandle          item_transforms;
    RenderGraph::PassTimingCallback pass_timing;
    RenderGraph::AsyncSubmitter    async_submitter;
    bool                  supports_multi_draw_indirect = true;
    bool                  supports_draw_indirect_first_instance = true;
    bool                  compiled = false;
    // True when passes or resources changed and the dependency graph,
    // execution order and per-pass render info must be rebuilt.
    bool                  structure_dirty = true;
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
        structure_dirty = true;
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
        structure_dirty = true;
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
        structure_dirty = true;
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
        structure_dirty = true;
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
        structure_dirty = true;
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

    void prepareRenderInfo() {
        for (Pass& pass : passes) {
            Pass::RenderInfo& info = pass.render_info;
            info.color_attachments.clear();
            info.input_attachments.clear();
            info.depth_attachment = nullptr;
            info.needs_multi_pass = false;
            info.single_pass_info = {};
            info.subpass_infos.clear();
            info.has_resolve = false;
            info.resolve_swapchain = false;
            info.resolve_source = nullptr;
            info.resolve_target = nullptr;
            info.has_depth_resolve = false;
            info.depth_resolve_source = nullptr;
            info.depth_resolve_target = nullptr;
            info.depth_resolve_mode = DepthResolveMode::Average;

            const auto add_colors = [&](const std::vector<uint32_t>& list) {
                for (uint32_t resource : list) {
                    const ResourceRecord& record = resources[resource];
                    if (record.kind != ResourceKind::Texture ||
                        record.is_depth) {
                        continue;
                    }
                    if (std::find(info.color_attachments.begin(),
                                  info.color_attachments.end(),
                                  record.pointer) ==
                        info.color_attachments.end()) {
                        info.color_attachments.push_back(record.pointer);
                    }
                }
            };
            add_colors(pass.writes);
            add_colors(pass.read_writes);

            for (uint32_t resource : pass.writes) {
                const ResourceRecord& record = resources[resource];
                if (record.kind == ResourceKind::Texture && record.is_depth) {
                    info.depth_attachment = record.pointer;
                    break;
                }
            }
            if (info.depth_attachment == nullptr) {
                for (uint32_t resource : pass.read_writes) {
                    const ResourceRecord& record = resources[resource];
                    if (record.kind == ResourceKind::Texture &&
                        record.is_depth) {
                        info.depth_attachment = record.pointer;
                        break;
                    }
                }
            }

            info.input_attachments.reserve(pass.input_attachments.size());
            for (uint32_t resource : pass.input_attachments) {
                info.input_attachments.push_back(resources[resource].pointer);
            }

            for (const Pass::Resolve& resolve : pass.resolves) {
                if (resolve.depth) {
                    info.has_depth_resolve = true;
                    info.depth_resolve_source =
                        resources[resolve.source].pointer;
                    info.depth_resolve_target =
                        resources[resolve.target].pointer;
                    info.depth_resolve_mode = resolve.mode;
                } else {
                    info.has_resolve = true;
                    info.resolve_swapchain = resolve.target_swapchain;
                    info.resolve_source = resources[resolve.source].pointer;
                    if (!resolve.target_swapchain) {
                        info.resolve_target =
                            resources[resolve.target].pointer;
                    }
                }
            }

            info.needs_multi_pass =
                !info.resolve_swapchain &&
                (info.color_attachments.size() > 1 ||
                 (pass.write_swapchain && !info.color_attachments.empty()));

            info.single_pass_info.swapchain = pass.write_swapchain;
            info.single_pass_info.colors = info.color_attachments;
            info.single_pass_info.inputs = info.input_attachments;
            info.single_pass_info.color_load_op = pass.color_load_op;
            info.single_pass_info.depth_load_op = pass.depth_load_op;

            if (!pass.subpasses.empty()) {
                info.subpass_infos.reserve(pass.subpasses.size());
                for (const Pass::Subpass& subpass : pass.subpasses) {
                    detail::SubpassBeginInfo sub_info;
                    sub_info.swapchain = subpass.write_swapchain;
                    sub_info.color_load_op = subpass.color_load_op;
                    sub_info.depth_load_op = subpass.depth_load_op;
                    sub_info.colors.reserve(subpass.colors.size());
                    for (uint32_t resource : subpass.colors) {
                        sub_info.colors.push_back(resources[resource].pointer);
                    }
                    sub_info.inputs.reserve(subpass.inputs.size());
                    for (uint32_t resource : subpass.inputs) {
                        sub_info.inputs.push_back(resources[resource].pointer);
                    }
                    if (subpass.resolve_color != ~0u) {
                        sub_info.resolve_color =
                            resources[subpass.resolve_color].pointer;
                    }
                    if (subpass.resolve_depth != ~0u) {
                        sub_info.resolve_depth =
                            resources[subpass.resolve_depth].pointer;
                    }
                    sub_info.depth_resolve_mode = subpass.depth_resolve_mode;
                    info.subpass_infos.push_back(std::move(sub_info));
                }
                if (pass.write_swapchain && !info.subpass_infos.empty()) {
                    const bool has_swapchain =
                        std::any_of(info.subpass_infos.begin(),
                                    info.subpass_infos.end(),
                                    [](const detail::SubpassBeginInfo& sub_info) {
                                        return sub_info.swapchain;
                                    });
                    if (!has_swapchain) {
                        info.subpass_infos.front().swapchain = true;
                    }
                }
            }
        }
    }

    void planBarriers() {
        barriers.clear();
        barrier_ranges.assign(passes.size(), {0u, 0u});
        const size_t resource_count = resources.size();
        if (resource_count == 0) {
            return;
        }

        barrier_last_usage.assign(
            resource_count, detail::GraphResourceUsage::Undefined);
        barrier_last_write.assign(resource_count, 0);
        barrier_usage.resize(resource_count);
        barrier_reads.resize(resource_count);
        barrier_writes.resize(resource_count);

        if (backend != nullptr) {
            for (uint32_t index = 0; index < resource_count; ++index) {
                const ResourceRecord& resource = resources[index];
                barrier_last_usage[index] = backend->lastUsage(
                    resource.pointer,
                    resource.kind == ResourceKind::Buffer);
                barrier_last_write[index] =
                    isWriteUsage(barrier_last_usage[index]) ? 1 : 0;
            }
        }

        for (uint32_t pass_index : execution_order) {
            const Pass& pass = passes[pass_index];
            const uint32_t barrier_begin =
                static_cast<uint32_t>(barriers.size());
            if (!pass.enabled) {
                barrier_ranges[pass_index] = {barrier_begin, barrier_begin};
                continue;
            }

            std::fill(barrier_usage.begin(), barrier_usage.end(),
                      detail::GraphResourceUsage::Undefined);
            std::fill(barrier_reads.begin(), barrier_reads.end(), 0);
            std::fill(barrier_writes.begin(), barrier_writes.end(), 0);

            for (uint32_t resource : pass.writes) {
                barrier_usage[resource] = writeUsage(resources[resource]);
                barrier_writes[resource] = 1;
            }
            for (uint32_t resource : pass.read_writes) {
                if (barrier_usage[resource] ==
                        detail::GraphResourceUsage::Undefined ||
                    barrier_usage[resource] ==
                        detail::GraphResourceUsage::ShaderWrite) {
                    barrier_usage[resource] =
                        readWriteUsage(resources[resource]);
                }
                barrier_reads[resource] = 1;
                barrier_writes[resource] = 1;
            }
            for (uint32_t resource : pass.storage_writes) {
                if (barrier_usage[resource] ==
                    detail::GraphResourceUsage::Undefined) {
                    barrier_usage[resource] =
                        detail::GraphResourceUsage::ShaderWrite;
                }
                barrier_writes[resource] = 1;
            }
            for (uint32_t resource : pass.reads) {
                barrier_reads[resource] = 1;
                if (barrier_usage[resource] ==
                    detail::GraphResourceUsage::Undefined) {
                    barrier_usage[resource] = readUsage(resources[resource]);
                } else if (barrier_usage[resource] ==
                           detail::GraphResourceUsage::ShaderWrite) {
                    barrier_usage[resource] =
                        detail::GraphResourceUsage::ShaderReadWrite;
                }
            }
            for (uint32_t resource : pass.input_attachments) {
                barrier_reads[resource] = 1;
                if (barrier_usage[resource] ==
                    detail::GraphResourceUsage::Undefined) {
                    barrier_usage[resource] =
                        detail::GraphResourceUsage::InputAttachment;
                } else if (barrier_usage[resource] ==
                           detail::GraphResourceUsage::ShaderWrite) {
                    barrier_usage[resource] =
                        detail::GraphResourceUsage::ShaderReadWrite;
                }
            }
            for (const Pass::Resolve& resolve : pass.resolves) {
                if (resolve.target_swapchain) {
                    continue;
                }
                barrier_usage[resolve.target] =
                    writeUsage(resources[resolve.target]);
                barrier_writes[resolve.target] = 1;
            }
            for (const Pass::Subpass& subpass : pass.subpasses) {
                if (subpass.resolve_color != ~0u) {
                    barrier_usage[subpass.resolve_color] =
                        writeUsage(resources[subpass.resolve_color]);
                    barrier_writes[subpass.resolve_color] = 1;
                }
                if (subpass.resolve_depth != ~0u) {
                    barrier_usage[subpass.resolve_depth] =
                        writeUsage(resources[subpass.resolve_depth]);
                    barrier_writes[subpass.resolve_depth] = 1;
                }
            }

            for (uint32_t resource = 0; resource < resource_count;
                 ++resource) {
                const detail::GraphResourceUsage current =
                    barrier_usage[resource];
                if (current == detail::GraphResourceUsage::Undefined) {
                    continue;
                }
                // A barrier is required on any usage/layout change, and also
                // when access hazards exist even with an unchanged usage:
                // WAW/RAW after a write, WAR after a read.
                const bool after_write_hazard =
                    barrier_last_write[resource] != 0 &&
                    (barrier_reads[resource] != 0 ||
                     barrier_writes[resource] != 0);
                const bool after_read_hazard =
                    barrier_last_write[resource] == 0 &&
                    barrier_writes[resource] != 0;
                if (current == barrier_last_usage[resource] &&
                    !after_write_hazard && !after_read_hazard) {
                    continue;
                }
                barriers.push_back(Barrier{pass_index, resource,
                                           barrier_last_usage[resource],
                                           current});
                barrier_last_usage[resource] = current;
                barrier_last_write[resource] =
                    (barrier_writes[resource] != 0 ||
                     isWriteUsage(current))
                        ? 1
                        : 0;
            }

            barrier_ranges[pass_index] = {
                barrier_begin, static_cast<uint32_t>(barriers.size())};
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
        barrier_ranges.clear();
        indirect_commands = {};
        indirect_stride = 0;
        indirect_enabled = false;
        item_transforms = {};
        compiled = false;
        structure_dirty = true;
    }
};


}  // namespace loom
