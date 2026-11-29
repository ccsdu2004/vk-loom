#include <loom/internal/GraphInternal.h>

#include <cstdio>

namespace loom::detail {

void PassExecutor::execute(RenderGraph::Impl& graph,
                            CommandBuffer& command_buffer,
                            const FrameParams& params,
                            std::span<const RenderItem> items,
                            DeletionQueue* deletion_queue) {
    if (!graph.compiled) {
        graph.last_error = "compile() must be called before execute()";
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

    for (uint32_t pass_index : graph.execution_order) {
        RenderGraph::Impl::Pass& pass = graph.passes[pass_index];
        if (!pass.enabled) {
            continue;
        }

        const auto applyBarriers = [&](CommandBuffer& target) {
            if (graph.backend == nullptr ||
                pass_index >= graph.barrier_ranges.size()) {
                return;
            }
            const auto [begin, end] = graph.barrier_ranges[pass_index];
            for (uint32_t index = begin; index < end; ++index) {
                const RenderGraph::Impl::Barrier& barrier =
                    graph.barriers[index];
                const RenderGraph::Impl::ResourceRecord& resource =
                    graph.resources[barrier.resource];
                graph.backend->transition(
                    target, resource.pointer,
                    resource.kind ==
                        RenderGraph::Impl::ResourceKind::Buffer,
                    barrier.before, barrier.after);
            }
        };

        FrameParams pass_params = params;
        if (pass.camera.has_value()) {
            pass_params.view_matrix = pass.camera->view();
            pass_params.projection_matrix = pass.camera->projection();
            pass_params.camera_position = pass.camera->position();
        }

        if (pass.compute_queue && graph.async_submitter) {
            if (graph.pass_timing) {
                graph.pass_timing(pass_index, pass.name, true);
            }
            const auto submitted = graph.async_submitter(
                [&](CommandBuffer& async_buffer) {
                    applyBarriers(async_buffer);
                    if (pass.callback) {
                        pass.callback(async_buffer, pass_params);
                    }
                });
            if (!submitted) {
                graph.last_error = "async pass '" + pass.name +
                                   "' failed: " +
                                   submitted.error().message;
                std::fprintf(stderr,
                             "loom: RenderGraph: async pass '%s' failed: %s\n",
                             pass.name.c_str(),
                             submitted.error().message.c_str());
            }
            if (graph.pass_timing) {
                graph.pass_timing(pass_index, pass.name, false);
            }
            continue;
        }

        applyBarriers(command_buffer);

        if (graph.pass_timing) {
            graph.pass_timing(pass_index, pass.name, true);
        }

        const auto recordPassWork = [&] {
            if (pass.callback) {
                pass.callback(command_buffer, pass_params);
            }

            if (graph.submit_policy == nullptr) {
                return;
            }
            for (const MaterialHandle& override_material :
                 pass.submit_batches) {
                SubmitContext context{command_buffer, pass_params, frame,
                                      items, override_material};
                context.indirect_commands = graph.indirect_commands;
                context.indirect_stride = graph.indirect_stride;
                context.gpu_culled = graph.indirect_enabled;
                context.item_transforms = graph.item_transforms;
                context.supports_multi_draw_indirect =
                    graph.supports_multi_draw_indirect;
                context.supports_draw_indirect_first_instance =
                    graph.supports_draw_indirect_first_instance;
                graph.submit_policy->submit(context);
            }
        };

        RenderGraph::Impl::Pass::RenderInfo& render_info =
            pass.render_info;

        if (!render_info.subpass_infos.empty() && graph.backend != nullptr) {
            const bool rendering = graph.backend->beginMultiPass(
                command_buffer, render_info.subpass_infos,
                render_info.depth_attachment);
            for (size_t index = 0; index < pass.subpasses.size(); ++index) {
                if (index > 0 && rendering) {
                    graph.backend->nextSubpass(command_buffer);
                }
                if (pass.subpasses[index].callback) {
                    pass.subpasses[index].callback(command_buffer,
                                                   pass_params);
                }
            }
            recordPassWork();
            if (rendering) {
                graph.backend->endPass(command_buffer);
            }
            if (graph.pass_timing) {
                graph.pass_timing(pass_index, pass.name, false);
            }
            continue;
        }

        if (render_info.needs_multi_pass && graph.backend != nullptr) {
            const bool rendering = graph.backend->beginMultiPass(
                command_buffer,
                std::span<const detail::SubpassBeginInfo>(
                    &render_info.single_pass_info, 1),
                render_info.depth_attachment);
            recordPassWork();
            if (rendering) {
                graph.backend->endPass(command_buffer);
            }
            if (graph.pass_timing) {
                graph.pass_timing(pass_index, pass.name, false);
            }
            continue;
        }

        bool rendering = false;
        if (graph.backend != nullptr) {
            const void* first_color =
                render_info.color_attachments.empty()
                    ? nullptr
                    : render_info.color_attachments.front();
            detail::PassResolveInfo resolve_info;
            const detail::PassResolveInfo* resolve_ptr = nullptr;
            if (render_info.has_resolve ||
                render_info.has_depth_resolve) {
                resolve_info.source = render_info.resolve_source;
                resolve_info.target = render_info.resolve_target;
                resolve_info.swapchain = render_info.resolve_swapchain;
                resolve_info.depth_source =
                    render_info.depth_resolve_source;
                resolve_info.depth_target =
                    render_info.depth_resolve_target;
                resolve_info.depth_mode = render_info.depth_resolve_mode;
                resolve_ptr = &resolve_info;
            }
            const bool direct_swapchain =
                pass.write_swapchain && !render_info.resolve_swapchain;
            rendering = graph.backend->beginPass(
                command_buffer, direct_swapchain, first_color,
                render_info.depth_attachment, render_info.input_attachments,
                pass.color_load_op, pass.depth_load_op, resolve_ptr);
        }

        recordPassWork();

        if (rendering) {
            graph.backend->endPass(command_buffer);
        }

        if (graph.pass_timing) {
            graph.pass_timing(pass_index, pass.name, false);
        }
    }
}

}  // namespace loom::detail
