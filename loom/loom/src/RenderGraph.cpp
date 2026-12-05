#include <loom/RenderGraph.h>

#include <loom/Camera.h>
#include <loom/DeletionQueue.h>
#include <loom/internal/Buffer.h>
#include <loom/internal/GraphInternal.h>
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

}  // namespace

namespace detail {

struct PassBuilderState {
    RenderGraph::Impl* graph = nullptr;
    uint32_t          pass_index = 0;
};

}  // namespace detail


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
    impl_->structure_dirty = true;

    detail::PassBuilderState state;
    state.graph = impl_.get();
    state.pass_index = pass_index;

    PassBuilder builder(&state);
    declare(builder);
}

uint32_t RenderGraph::passCount() const noexcept {
    return impl_ != nullptr ? static_cast<uint32_t>(impl_->passes.size()) : 0;
}

void RenderGraph::setPassEnabled(uint32_t pass_index, bool enabled) {
    if (impl_ == nullptr || pass_index >= impl_->passes.size()) {
        return;
    }
    Impl::Pass& pass = impl_->passes[pass_index];
    if (pass.enabled == enabled) {
        return;
    }
    pass.enabled = enabled;
    // Execution and barrier planning read the flag, but require a fresh
    // compile() so execute() cannot use a stale barrier plan.
    impl_->compiled = false;
}

void RenderGraph::setRequireSwapchain(bool required) {
    if (impl_ != nullptr && impl_->require_swapchain != required) {
        impl_->require_swapchain = required;
        impl_->compiled = false;
        impl_->structure_dirty = true;
    }
}



bool RenderGraph::compile() {
    if (impl_ == nullptr) {
        return false;
    }
    impl_->last_error.clear();
    return detail::GraphValidator::validate(*impl_);
}

const std::string& RenderGraph::lastError() const noexcept {
    static const std::string empty;
    return impl_ != nullptr ? impl_->last_error : empty;
}

void RenderGraph::execute(CommandBuffer& command_buffer,
                          const FrameParams& params,
                          std::span<const RenderItem> items,
                          DeletionQueue* deletion_queue) {
    if (impl_ == nullptr) {
        return;
    }
    detail::PassExecutor::execute(*impl_, command_buffer, params, items,
                                   deletion_queue);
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

void RenderGraph::setAsyncSubmitter(AsyncSubmitter submitter) {
    if (impl_ != nullptr) {
        impl_->async_submitter = std::move(submitter);
    }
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
    return detail::GraphDiagnostics::exportDot(*impl_);
}

std::string RenderGraph::exportJson() const {
    if (impl_ == nullptr) {
        return "{}";
    }
    return detail::GraphDiagnostics::exportJson(*impl_);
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

TextureHandle PassBuilder::importTexture(std::string_view name,
                                         TextureHandle texture) {
    const uint32_t id = state_->graph->importTexture(name, texture);
    if (id == RenderGraph::Impl::kInvalidResource) {
        return {};
    }
    return texture;
}

BufferHandle PassBuilder::importBuffer(std::string_view name,
                                       BufferHandle buffer) {
    const uint32_t id = state_->graph->importBuffer(name, buffer);
    if (id == RenderGraph::Impl::kInvalidResource) {
        return {};
    }
    return buffer;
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

void PassBuilder::readCrossFrame(ResourceHandle resource) {
    RenderGraph::Impl::Pass& pass =
        state_->graph->passes[state_->pass_index];
    state_->graph->recordAccess(state_->pass_index, resource, nullptr,
                                &RenderGraph::Impl::Pass::reads);
    const uint32_t id = state_->graph->resolve(resource);
    if (id != RenderGraph::Impl::kInvalidResource) {
        pass.cross_frame_reads.push_back(id);
    }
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

void PassBuilder::resolve(ResourceHandle source, ResourceHandle target) {
    RenderGraph::Impl& graph = *state_->graph;
    RenderGraph::Impl::Pass& pass = graph.passes[state_->pass_index];
    const uint32_t source_id = graph.resolve(source);
    const uint32_t target_id = graph.resolve(target);
    if (source_id == RenderGraph::Impl::kInvalidResource ||
        target_id == RenderGraph::Impl::kInvalidResource) {
        pass.has_undeclared_resource = true;
        return;
    }
    if (std::find(pass.writes.begin(), pass.writes.end(), source_id) ==
        pass.writes.end()) {
        pass.writes.push_back(source_id);
    }
    pass.resolves.push_back({source_id, target_id, false, false,
                             DepthResolveMode::Average});
    graph.structure_dirty = true;
}

void PassBuilder::resolveDepth(ResourceHandle source, ResourceHandle target,
                               DepthResolveMode mode) {
    RenderGraph::Impl& graph = *state_->graph;
    RenderGraph::Impl::Pass& pass = graph.passes[state_->pass_index];
    const uint32_t source_id = graph.resolve(source);
    const uint32_t target_id = graph.resolve(target);
    if (source_id == RenderGraph::Impl::kInvalidResource ||
        target_id == RenderGraph::Impl::kInvalidResource) {
        pass.has_undeclared_resource = true;
        return;
    }
    if (std::find(pass.writes.begin(), pass.writes.end(), source_id) ==
        pass.writes.end()) {
        pass.writes.push_back(source_id);
    }
    pass.resolves.push_back(
        {source_id, target_id, false, true, mode});
    graph.structure_dirty = true;
}

void PassBuilder::resolveSwapchain(ResourceHandle source) {
    RenderGraph::Impl& graph = *state_->graph;
    RenderGraph::Impl::Pass& pass = graph.passes[state_->pass_index];
    const uint32_t source_id = graph.resolve(source);
    if (source_id == RenderGraph::Impl::kInvalidResource) {
        pass.has_undeclared_resource = true;
        return;
    }
    if (std::find(pass.writes.begin(), pass.writes.end(), source_id) ==
        pass.writes.end()) {
        pass.writes.push_back(source_id);
    }
    pass.write_swapchain = true;
    pass.resolves.push_back({source_id,
                             RenderGraph::Impl::kInvalidResource, true,
                             false, DepthResolveMode::Average});
    graph.structure_dirty = true;
}

void PassBuilder::setLoadOp(LoadOp color_load_op, LoadOp depth_load_op) {
    RenderGraph::Impl::Pass& pass =
        state_->graph->passes[state_->pass_index];
    pass.color_load_op = color_load_op;
    pass.depth_load_op = depth_load_op;
}

void PassBuilder::writeStorage(ResourceHandle resource) {
    RenderGraph::Impl& graph = *state_->graph;
    RenderGraph::Impl::Pass& pass = graph.passes[state_->pass_index];
    const uint32_t id = graph.resolve(resource);
    if (id == RenderGraph::Impl::kInvalidResource) {
        pass.has_undeclared_resource = true;
        return;
    }
    pass.storage_writes.push_back(id);
}

void PassBuilder::setComputeQueue() {
    state_->graph->passes[state_->pass_index].compute_queue = true;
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
        if (desc.resolve_color) {
            const uint32_t id =
                state_->graph->resolve(ResourceHandle{desc.resolve_color});
            if (id == RenderGraph::Impl::kInvalidResource) {
                pass.has_undeclared_resource = true;
            } else {
                subpass.resolve_color = id;
            }
        }
        if (desc.resolve_depth) {
            const uint32_t id =
                state_->graph->resolve(ResourceHandle{desc.resolve_depth});
            if (id == RenderGraph::Impl::kInvalidResource) {
                pass.has_undeclared_resource = true;
            } else {
                subpass.resolve_depth = id;
            }
        }
        subpass.depth_resolve_mode = desc.depth_resolve_mode;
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
