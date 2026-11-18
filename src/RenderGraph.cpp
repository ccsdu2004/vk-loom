#include <loom/RenderGraph.h>

#include <loom/Camera.h>
#include <loom/DeletionQueue.h>
#include <loom/internal/Buffer.h>
#include <loom/internal/FrameContextState.h>
#include <loom/internal/Texture.h>
#include <loom/internal/RenderGraphBackend.h>
#include <loom/internal/ResourceFactory.h>
#include <loom/policy/SubmitPolicy.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace loom {

namespace {

template <typename T>
ResourceView<T> makeView(T* resource) noexcept {
    BorrowedResource<T> borrowed(resource);
    return ResourceView<T>(borrowed);
}

const void* resourcePointer(const ResourceHandle& resource) noexcept {
    if (const auto* texture = std::get_if<TextureHandle>(&resource)) {
        return texture->get();
    }
    if (const auto* buffer = std::get_if<BufferHandle>(&resource)) {
        return buffer->get();
    }
    return nullptr;
}

std::string escapeDot(const std::string& text) {
    std::string escaped;
    escaped.reserve(text.size());
    for (char character : text) {
        if (character == '"' || character == '\\') {
            escaped.push_back('\\');
        }
        escaped.push_back(character);
    }
    return escaped;
}

const char* usageName(detail::GraphResourceUsage usage) noexcept {
    switch (usage) {
        case detail::GraphResourceUsage::Undefined:
            return "undefined";
        case detail::GraphResourceUsage::Sampled:
            return "sampled";
        case detail::GraphResourceUsage::ColorAttachment:
            return "color_attachment";
        case detail::GraphResourceUsage::DepthAttachment:
            return "depth_attachment";
        case detail::GraphResourceUsage::ShaderRead:
            return "shader_read";
        case detail::GraphResourceUsage::InputAttachment:
            return "input_attachment";
        case detail::GraphResourceUsage::ShaderWrite:
            return "shader_write";
        case detail::GraphResourceUsage::TransferSrc:
            return "transfer_src";
        case detail::GraphResourceUsage::TransferDst:
            return "transfer_dst";
        case detail::GraphResourceUsage::Present:
            return "present";
    }
    return "unknown";
}

std::string escapeJson(const std::string& text) {
    std::string escaped;
    escaped.reserve(text.size());
    for (char character : text) {
        switch (character) {
            case '"':
                escaped += "\\\"";
                break;
            case '\\':
                escaped += "\\\\";
                break;
            case '\n':
                escaped += "\\n";
                break;
            case '\r':
                escaped += "\\r";
                break;
            case '\t':
                escaped += "\\t";
                break;
            default:
                escaped.push_back(character);
                break;
        }
    }
    return escaped;
}

}  // namespace

namespace detail {

struct PassBuilderState {
    RenderGraph::Impl* graph = nullptr;
    uint32_t          pass_index = 0;
};

}  // namespace detail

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
    bool                  supports_multi_draw_indirect = true;
    bool                  supports_draw_indirect_first_instance = true;
    bool                  compiled = false;
    bool                  require_swapchain = true;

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

    uint32_t resolve(const ResourceHandle& resource) const {
        const auto found = resource_ids.find(resourcePointer(resource));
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
                          resource) != pass.read_writes.end();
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
                created = backend->createBuffer(resource.pointer,
                                                resource.buffer_desc);
            } else if (resource.is_depth) {
                created = backend->createDepth(resource.pointer,
                                               resource.depth_desc);
            } else {
                created = backend->createTexture(resource.pointer,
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
        if (backend != nullptr) {
            for (uint32_t index = 0; index < resources.size(); ++index) {
                const ResourceRecord& resource = resources[index];
                last_usage[index] = backend->lastUsage(
                    resource.pointer,
                    resource.kind == ResourceKind::Buffer);
            }
        }

        for (uint32_t pass_index : execution_order) {
            const Pass& pass = passes[pass_index];
            std::vector<detail::GraphResourceUsage> usage(
                resources.size(), detail::GraphResourceUsage::Undefined);

            for (uint32_t resource : pass.writes) {
                usage[resource] = writeUsage(resources[resource]);
            }
            for (uint32_t resource : pass.read_writes) {
                usage[resource] = writeUsage(resources[resource]);
            }
            for (uint32_t resource : pass.reads) {
                if (usage[resource] == detail::GraphResourceUsage::Undefined) {
                    usage[resource] = readUsage(resources[resource]);
                }
            }
            for (uint32_t resource : pass.input_attachments) {
                if (usage[resource] == detail::GraphResourceUsage::Undefined) {
                    usage[resource] =
                        detail::GraphResourceUsage::InputAttachment;
                }
            }

            for (uint32_t resource = 0; resource < resources.size();
                 ++resource) {
                const detail::GraphResourceUsage current = usage[resource];
                if (current == detail::GraphResourceUsage::Undefined ||
                    current == last_usage[resource]) {
                    continue;
                }
                barriers.push_back(
                    Barrier{pass_index, resource, last_usage[resource], current});
                last_usage[resource] = current;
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

RenderGraph::RenderGraph(std::unique_ptr<Impl> impl) noexcept
    : impl_(std::move(impl)) {}

RenderGraph::~RenderGraph() = default;

RenderGraph::RenderGraph(RenderGraph&&) noexcept = default;

RenderGraph& RenderGraph::operator=(RenderGraph&&) noexcept = default;

void RenderGraph::clear() {
    if (impl_ != nullptr) {
        impl_->clear();
    }
}

void RenderGraph::addPass(std::string_view name,
                          std::function<void(PassBuilder&)> declare) {
    if (impl_ == nullptr) {
        return;
    }

    const uint32_t pass_index = static_cast<uint32_t>(impl_->passes.size());
    impl_->passes.push_back(Impl::Pass{});
    impl_->passes.back().name = std::string(name);
    impl_->compiled = false;

    detail::PassBuilderState state;
    state.graph = impl_.get();
    state.pass_index = pass_index;

    PassBuilder builder(&state);
    declare(builder);
}

void RenderGraph::setRequireSwapchain(bool required) {
    if (impl_ != nullptr) {
        impl_->require_swapchain = required;
    }
}

bool RenderGraph::compile() {
    if (impl_ == nullptr) {
        return false;
    }

    Impl& graph = *impl_;
    graph.compiled = false;
    graph.execution_order.clear();
    for (Impl::Pass& pass : graph.passes) {
        pass.dependencies.clear();
        pass.dependents.clear();
    }

    auto fail = [&graph](const std::string& message) {
        std::fprintf(stderr, "loom: RenderGraph::compile: %s\n", message.c_str());
        graph.compiled = false;
        return false;
    };

    uint32_t swapchain_pass = Impl::kInvalidResource;
    for (uint32_t index = 0; index < graph.passes.size(); ++index) {
        const Impl::Pass& pass = graph.passes[index];
        if (pass.has_undeclared_resource) {
            return fail("pass '" + pass.name +
                        "' references a resource that belongs to no graph");
        }
        if (pass.write_swapchain) {
            if (swapchain_pass != Impl::kInvalidResource) {
                return fail("more than one pass calls writeSwapchain()");
            }
            swapchain_pass = index;
        }
    }

    if (swapchain_pass == Impl::kInvalidResource && graph.require_swapchain) {
        return fail("no pass calls writeSwapchain()");
    }

    std::vector<std::set<uint32_t>> edges(graph.passes.size());
    std::vector<uint32_t> indegree(graph.passes.size(), 0);

    for (uint32_t resource = 0; resource < graph.resources.size(); ++resource) {
        std::vector<uint32_t> writers;
        std::vector<uint32_t> readers;
        for (uint32_t pass_index = 0; pass_index < graph.passes.size();
             ++pass_index) {
            const Impl::Pass& pass = graph.passes[pass_index];
            const bool writes =
                std::find(pass.writes.begin(), pass.writes.end(), resource) !=
                    pass.writes.end() ||
                std::find(pass.read_writes.begin(), pass.read_writes.end(),
                          resource) != pass.read_writes.end();
            const bool reads =
                std::find(pass.reads.begin(), pass.reads.end(), resource) !=
                    pass.reads.end() ||
                std::find(pass.read_writes.begin(), pass.read_writes.end(),
                          resource) != pass.read_writes.end();
            if (writes) {
                writers.push_back(pass_index);
            }
            if (reads) {
                readers.push_back(pass_index);
            }
        }

        for (uint32_t writer : writers) {
            for (uint32_t reader : readers) {
                if (writer == reader) {
                    continue;
                }
                if (edges[writer].insert(reader).second) {
                    ++indegree[reader];
                }
            }
        }
    }

    for (uint32_t pass_index = 0; pass_index < graph.passes.size();
         ++pass_index) {
        for (uint32_t dependent : edges[pass_index]) {
            graph.passes[pass_index].dependents.push_back(dependent);
            graph.passes[dependent].dependencies.push_back(pass_index);
        }
    }

    std::set<uint32_t> ready;
    for (uint32_t pass_index = 0; pass_index < graph.passes.size();
         ++pass_index) {
        if (indegree[pass_index] == 0) {
            ready.insert(pass_index);
        }
    }

    while (!ready.empty()) {
        const uint32_t pass_index = *ready.begin();
        ready.erase(ready.begin());
        graph.execution_order.push_back(pass_index);

        for (uint32_t dependent : edges[pass_index]) {
            if (--indegree[dependent] == 0) {
                ready.insert(dependent);
            }
        }
    }

    if (graph.execution_order.size() != graph.passes.size()) {
        return fail("dependency cycle detected");
    }

    if (!graph.prepareBackendResources()) {
        return fail("resource creation failed");
    }

    graph.planBarriers();

    graph.compiled = true;
    return true;
}

void RenderGraph::execute(CommandBuffer& command_buffer,
                          const FrameParams& params,
                          std::span<const RenderItem> items,
                          DeletionQueue* deletion_queue) {
    if (impl_ == nullptr) {
        return;
    }
    if (!impl_->compiled) {
        std::fprintf(stderr,
                     "loom: RenderGraph::execute: compile() must be called "
                     "before execute()\n");
        return;
    }

    detail::FrameContextState frame_state;
    frame_state.command_buffer = &command_buffer;
    DeletionQueue fallback_deletion_queue;
    frame_state.deletion_queue =
        deletion_queue != nullptr ? deletion_queue : &fallback_deletion_queue;
    const FrameContext frame = detail::ResourceFactory::makeFrameContext(
        frame_state);

    for (uint32_t pass_index : impl_->execution_order) {
        Impl::Pass& pass = impl_->passes[pass_index];

        if (impl_->backend != nullptr) {
            for (const Impl::Barrier& barrier : impl_->barriers) {
                if (barrier.pass != pass_index) {
                    continue;
                }
                const Impl::ResourceRecord& resource =
                    impl_->resources[barrier.resource];
                impl_->backend->transition(
                    command_buffer, resource.pointer,
                    resource.kind == Impl::ResourceKind::Buffer,
                    barrier.before, barrier.after);
            }
        }

        const void* color_attachment = nullptr;
        const void* depth_attachment = nullptr;
        for (uint32_t resource : pass.writes) {
            const Impl::ResourceRecord& record = impl_->resources[resource];
            if (record.kind != Impl::ResourceKind::Texture) {
                continue;
            }
            if (record.is_depth) {
                if (depth_attachment == nullptr) {
                    depth_attachment = record.pointer;
                }
            } else if (color_attachment == nullptr) {
                color_attachment = record.pointer;
            }
        }
        for (uint32_t resource : pass.read_writes) {
            const Impl::ResourceRecord& record = impl_->resources[resource];
            if (record.kind != Impl::ResourceKind::Texture) {
                continue;
            }
            if (record.is_depth) {
                if (depth_attachment == nullptr) {
                    depth_attachment = record.pointer;
                }
            } else if (color_attachment == nullptr) {
                color_attachment = record.pointer;
            }
        }

        std::vector<const void*> input_attachments;
        input_attachments.reserve(pass.input_attachments.size());
        for (uint32_t resource : pass.input_attachments) {
            input_attachments.push_back(impl_->resources[resource].pointer);
        }

        FrameParams pass_params = params;
        if (pass.camera.has_value()) {
            pass_params.view_matrix = pass.camera->view();
            pass_params.projection_matrix = pass.camera->projection();
            pass_params.camera_position = pass.camera->position();
        }

        if (impl_->pass_timing) {
            impl_->pass_timing(pass_index, pass.name, true);
        }

        if (!pass.subpasses.empty() && impl_->backend != nullptr) {
            std::vector<detail::SubpassBeginInfo> subpass_infos;
            subpass_infos.reserve(pass.subpasses.size());
            for (const Impl::Pass::Subpass& subpass : pass.subpasses) {
                detail::SubpassBeginInfo info;
                info.swapchain = subpass.write_swapchain;
                info.color_load_op = subpass.color_load_op;
                info.depth_load_op = subpass.depth_load_op;
                info.colors.reserve(subpass.colors.size());
                for (uint32_t resource : subpass.colors) {
                    info.colors.push_back(
                        impl_->resources[resource].pointer);
                }
                info.inputs.reserve(subpass.inputs.size());
                for (uint32_t resource : subpass.inputs) {
                    info.inputs.push_back(
                        impl_->resources[resource].pointer);
                }
                subpass_infos.push_back(std::move(info));
            }

            const bool rendering = impl_->backend->beginMultiPass(
                command_buffer, subpass_infos, depth_attachment);
            for (size_t index = 0; index < pass.subpasses.size(); ++index) {
                if (index > 0 && rendering) {
                    impl_->backend->nextSubpass(command_buffer);
                }
                if (pass.subpasses[index].callback) {
                    pass.subpasses[index].callback(command_buffer,
                                                   pass_params);
                }
            }
            if (rendering) {
                impl_->backend->endPass(command_buffer);
            }
            if (impl_->pass_timing) {
                impl_->pass_timing(pass_index, pass.name, false);
            }
            continue;
        }

        bool rendering = false;
        if (impl_->backend != nullptr) {
            rendering = impl_->backend->beginPass(
                command_buffer, pass.write_swapchain, color_attachment,
                depth_attachment, input_attachments, pass.color_load_op,
                pass.depth_load_op);
        }

        if (pass.callback) {
            pass.callback(command_buffer, pass_params);
        }

        if (impl_->submit_policy != nullptr) {
            for (const MaterialHandle& override_material :
                 pass.submit_batches) {
                SubmitContext context{command_buffer, pass_params, frame,
                                      items, override_material};
                context.indirect_commands = impl_->indirect_commands;
                context.indirect_stride = impl_->indirect_stride;
                context.gpu_culled = impl_->indirect_enabled;
                context.item_transforms = impl_->item_transforms;
                context.supports_multi_draw_indirect =
                    impl_->supports_multi_draw_indirect;
                context.supports_draw_indirect_first_instance =
                    impl_->supports_draw_indirect_first_instance;
                impl_->submit_policy->submit(context);
            }
        }

        if (rendering) {
            impl_->backend->endPass(command_buffer);
        }

        if (impl_->pass_timing) {
            impl_->pass_timing(pass_index, pass.name, false);
        }
    }
}

void RenderGraph::setIndirectDraw(BufferHandle commands, uint32_t stride,
                                  bool enabled) {
    if (impl_ == nullptr) {
        return;
    }
    impl_->indirect_commands = commands;
    impl_->indirect_stride = stride;
    impl_->indirect_enabled = enabled && static_cast<bool>(commands);
}

void RenderGraph::setItemTransforms(BufferHandle transforms) {
    if (impl_ == nullptr) {
        return;
    }
    impl_->item_transforms = transforms;
}

void RenderGraph::setSubmitCapabilities(bool multi_draw_indirect,
                                        bool draw_indirect_first_instance) {
    if (impl_ == nullptr) {
        return;
    }
    impl_->supports_multi_draw_indirect = multi_draw_indirect;
    impl_->supports_draw_indirect_first_instance =
        draw_indirect_first_instance;
}

void RenderGraph::setPassTimingCallback(PassTimingCallback callback) {
    if (impl_ != nullptr) {
        impl_->pass_timing = std::move(callback);
    }
}

std::string RenderGraph::exportDot() const {
    if (impl_ == nullptr) {
        return "digraph loom_render_graph {\n}\n";
    }

    const Impl& graph = *impl_;
    std::ostringstream out;
    out << "digraph loom_render_graph {\n";
    out << "  rankdir=LR;\n";

    for (uint32_t index = 0; index < graph.passes.size(); ++index) {
        out << "  pass" << index << " [label=\""
            << escapeDot(graph.passes[index].name) << "\"];\n";
    }

    for (uint32_t index = 0; index < graph.passes.size(); ++index) {
        for (uint32_t dependent : graph.passes[index].dependents) {
            out << "  pass" << index << " -> pass" << dependent << ";\n";
        }
    }

    for (uint32_t index = 0; index < graph.resources.size(); ++index) {
        const auto [first_use, last_use] = graph.resourceLifetime(index);
        out << "  resource" << index << " [shape=box,label=\""
            << escapeDot(graph.resources[index].name) << "\\n" << first_use
            << ".." << last_use << "\"];\n";
        for (uint32_t pass_index = 0; pass_index < graph.passes.size();
             ++pass_index) {
            const Impl::Pass& pass = graph.passes[pass_index];
            const bool writes =
                std::find(pass.writes.begin(), pass.writes.end(), index) !=
                    pass.writes.end() ||
                std::find(pass.read_writes.begin(), pass.read_writes.end(),
                          index) != pass.read_writes.end();
            const bool reads =
                std::find(pass.reads.begin(), pass.reads.end(), index) !=
                    pass.reads.end() ||
                std::find(pass.read_writes.begin(), pass.read_writes.end(),
                          index) != pass.read_writes.end();
            if (writes) {
                out << "  pass" << pass_index << " -> resource" << index
                    << " [label=\"write\"];\n";
            }
            if (reads) {
                out << "  pass" << pass_index << " -> resource" << index
                    << " [label=\"read\"];\n";
            }
        }
    }

    for (const Impl::Barrier& barrier : graph.barriers) {
        out << "  pass" << barrier.pass << " -> resource" << barrier.resource
            << " [label=\"" << usageName(barrier.before) << "->"
            << usageName(barrier.after) << "\",style=dashed];\n";
    }

    out << "  swapchain [shape=doublecircle,label=\"swapchain\"];\n";
    for (uint32_t index = 0; index < graph.passes.size(); ++index) {
        if (graph.passes[index].write_swapchain) {
            out << "  pass" << index << " -> swapchain [label=\"present\"];\n";
        }
    }
    out << "}\n";
    return out.str();
}

std::string RenderGraph::exportJson() const {
    if (impl_ == nullptr) {
        return "{}";
    }

    const Impl& graph = *impl_;
    std::ostringstream out;
    out << "{\n";
    out << "  \"passes\": [\n";
    for (uint32_t index = 0; index < graph.passes.size(); ++index) {
        const Impl::Pass& pass = graph.passes[index];
        out << "    {\"name\": \"" << escapeJson(pass.name)
            << "\", \"write_swapchain\": "
            << (pass.write_swapchain ? "true" : "false")
            << ", \"dependencies\": [";
        for (size_t dependency_index = 0;
             dependency_index < pass.dependencies.size(); ++dependency_index) {
            if (dependency_index != 0) {
                out << ", ";
            }
            out << pass.dependencies[dependency_index];
        }
        out << "]}";
        if (index + 1 != graph.passes.size()) {
            out << ",";
        }
        out << "\n";
    }
    out << "  ],\n";

    out << "  \"resources\": [\n";
    for (uint32_t index = 0; index < graph.resources.size(); ++index) {
        const Impl::ResourceRecord& resource = graph.resources[index];
        const auto [first_use, last_use] = graph.resourceLifetime(index);
        out << "    {\"name\": \"" << escapeJson(resource.name)
            << "\", \"kind\": \""
            << (resource.kind == Impl::ResourceKind::Texture ? "texture"
                                                             : "buffer")
            << "\", \"first_use\": " << first_use
            << ", \"last_use\": " << last_use << "}";
        if (index + 1 != graph.resources.size()) {
            out << ",";
        }
        out << "\n";
    }
    out << "  ],\n";

    uint32_t swapchain_pass = Impl::kInvalidResource;
    for (uint32_t index = 0; index < graph.passes.size(); ++index) {
        if (graph.passes[index].write_swapchain) {
            swapchain_pass = index;
            break;
        }
    }

    out << "  \"swapchain_pass\": "
        << (swapchain_pass == Impl::kInvalidResource
                ? "-1"
                : std::to_string(swapchain_pass))
        << ",\n";
    out << "  \"present\": true,\n";
    out << "  \"barriers\": [\n";
    for (size_t index = 0; index < graph.barriers.size(); ++index) {
        const Impl::Barrier& barrier = graph.barriers[index];
        out << "    {\"pass\": " << barrier.pass << ", \"resource\": \""
            << escapeJson(graph.resources[barrier.resource].name)
            << "\", \"from\": \"" << usageName(barrier.before)
            << "\", \"to\": \"" << usageName(barrier.after) << "\"}";
        if (index + 1 != graph.barriers.size()) {
            out << ",";
        }
        out << "\n";
    }
    out << "  ]\n";
    out << "}\n";
    return out.str();
}

PassBuilder::PassBuilder(detail::PassBuilderState* state) noexcept
    : state_(state) {}

TextureHandle PassBuilder::createTexture(std::string_view name,
                                          TextureDesc desc) {
    const uint32_t id = state_->graph->createTexture(name, desc);
    return makeView(static_cast<Texture*>(state_->graph->resources[id].pointer));
}

TextureHandle PassBuilder::createDepth(std::string_view name, DepthDesc desc) {
    const uint32_t id = state_->graph->createDepth(name, desc);
    return makeView(static_cast<Texture*>(state_->graph->resources[id].pointer));
}

BufferHandle PassBuilder::createBuffer(std::string_view name, BufferDesc desc) {
    const uint32_t id = state_->graph->createBuffer(name, desc);
    return makeView(static_cast<Buffer*>(state_->graph->resources[id].pointer));
}

void PassBuilder::read(ResourceHandle resource) {
    state_->graph->recordAccess(state_->pass_index, resource, nullptr,
                                &RenderGraph::Impl::Pass::reads);
}

void PassBuilder::write(ResourceHandle resource) {
    state_->graph->recordAccess(state_->pass_index, resource,
                                &RenderGraph::Impl::Pass::writes, nullptr);
}

void PassBuilder::readWrite(ResourceHandle resource) {
    state_->graph->recordAccess(state_->pass_index, resource,
                                &RenderGraph::Impl::Pass::read_writes, nullptr);
}

void PassBuilder::inputAttachment(ResourceHandle resource) {
    RenderGraph::Impl::Pass& pass =
        state_->graph->passes[state_->pass_index];
    state_->graph->recordAccess(state_->pass_index, resource, nullptr,
                                &RenderGraph::Impl::Pass::reads);
    const uint32_t id = state_->graph->resolve(resource);
    if (id != RenderGraph::Impl::kInvalidResource) {
        pass.input_attachments.push_back(id);
    }
}

void PassBuilder::writeSwapchain() {
    state_->graph->passes[state_->pass_index].write_swapchain = true;
}

void PassBuilder::setLoadOp(LoadOp color_load_op, LoadOp depth_load_op) {
    RenderGraph::Impl::Pass& pass =
        state_->graph->passes[state_->pass_index];
    pass.color_load_op = color_load_op;
    pass.depth_load_op = depth_load_op;
}

void PassBuilder::setSubpasses(std::vector<SubpassDesc> subpasses) {
    RenderGraph::Impl::Pass& pass =
        state_->graph->passes[state_->pass_index];
    pass.subpasses.clear();
    pass.subpasses.reserve(subpasses.size());
    for (SubpassDesc& desc : subpasses) {
        RenderGraph::Impl::Pass::Subpass subpass;
        subpass.write_swapchain = desc.write_swapchain;
        subpass.color_load_op = desc.color_load_op;
        subpass.depth_load_op = desc.depth_load_op;
        subpass.callback = std::move(desc.callback);
        if (desc.write_swapchain) {
            pass.write_swapchain = true;
        }
        std::vector<TextureHandle> color_list = std::move(desc.colors);
        if (color_list.empty() && desc.color) {
            color_list.push_back(desc.color);
        }
        for (const TextureHandle& color : color_list) {
            if (!color) {
                continue;
            }
            state_->graph->recordAccess(
                state_->pass_index, ResourceHandle{color},
                &RenderGraph::Impl::Pass::writes, nullptr);
            const uint32_t id =
                state_->graph->resolve(ResourceHandle{color});
            if (id != RenderGraph::Impl::kInvalidResource) {
                subpass.colors.push_back(id);
            }
        }
        for (const TextureHandle& input : desc.inputs) {
            if (!input) {
                continue;
            }
            state_->graph->recordAccess(
                state_->pass_index, ResourceHandle{input}, nullptr,
                &RenderGraph::Impl::Pass::reads);
            const uint32_t id =
                state_->graph->resolve(ResourceHandle{input});
            if (id != RenderGraph::Impl::kInvalidResource) {
                pass.input_attachments.push_back(id);
                subpass.inputs.push_back(id);
            }
        }
        pass.subpasses.push_back(std::move(subpass));
    }
}

void PassBuilder::submitItems(MaterialHandle override_material) {
    state_->graph->passes[state_->pass_index].submit_batches.push_back(
        override_material);
}

void PassBuilder::setCamera(const Camera& camera) {
    state_->graph->passes[state_->pass_index].camera = camera;
}

void PassBuilder::setCallback(
    std::function<void(CommandBuffer&, const FrameParams&)> callback) {
    state_->graph->passes[state_->pass_index].callback = std::move(callback);
}

namespace detail {

RenderGraph ResourceFactory::makeRenderGraph(
    SubmitPolicy& submit_policy, RenderGraphBackend* backend) {
    auto impl = std::make_unique<RenderGraph::Impl>();
    impl->submit_policy = &submit_policy;
    impl->backend = backend;
    return RenderGraph(std::move(impl));
}

void ResourceFactory::rebindSubmitPolicy(RenderGraph& graph,
                                         SubmitPolicy& submit_policy) {
    if (graph.impl_ != nullptr) {
        graph.impl_->submit_policy = &submit_policy;
    }
}

}  // namespace detail

}  // namespace loom
