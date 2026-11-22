#include <loom/internal/GraphInternal.h>

#include <algorithm>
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

        const auto applyBarriers = [&](CommandBuffer& target) {
            if (graph.backend == nullptr) {
                return;
            }
            for (const RenderGraph::Impl::Barrier& barrier : graph.barriers) {
                if (barrier.pass != pass_index) {
                    continue;
                }
                const RenderGraph::Impl::ResourceRecord& resource =
                    graph.resources[barrier.resource];
                graph.backend->transition(
                    target, resource.pointer,
                    resource.kind == RenderGraph::Impl::ResourceKind::Buffer,
                    barrier.before, barrier.after);
            }
        };

        std::vector<const void*> color_attachments;
        color_attachments.reserve(pass.writes.size() +
                                  pass.read_writes.size());
        const auto addColors = [&](const std::vector<uint32_t>& resources) {
            for (uint32_t resource : resources) {
                const RenderGraph::Impl::ResourceRecord& record =
                    graph.resources[resource];
                if (record.kind !=
                        RenderGraph::Impl::ResourceKind::Texture ||
                    record.is_depth) {
                    continue;
                }
                if (std::find(color_attachments.begin(),
                              color_attachments.end(),
                              record.pointer) == color_attachments.end()) {
                    color_attachments.push_back(record.pointer);
                }
            }
        };
        addColors(pass.writes);
        addColors(pass.read_writes);
        const void* first_color =
            color_attachments.empty() ? nullptr : color_attachments.front();

        const void* depth_attachment = nullptr;
        for (uint32_t resource : pass.writes) {
            const RenderGraph::Impl::ResourceRecord& record =
                graph.resources[resource];
            if (record.kind == RenderGraph::Impl::ResourceKind::Texture &&
                record.is_depth) {
                depth_attachment = record.pointer;
                break;
            }
        }
        if (depth_attachment == nullptr) {
            for (uint32_t resource : pass.read_writes) {
                const RenderGraph::Impl::ResourceRecord& record =
                    graph.resources[resource];
                if (record.kind == RenderGraph::Impl::ResourceKind::Texture &&
                    record.is_depth) {
                    depth_attachment = record.pointer;
                    break;
                }
            }
        }

        std::vector<const void*> input_attachments;
        input_attachments.reserve(pass.input_attachments.size());
        for (uint32_t resource : pass.input_attachments) {
            input_attachments.push_back(graph.resources[resource].pointer);
        }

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

        if (!pass.subpasses.empty() && graph.backend != nullptr) {
            std::vector<detail::SubpassBeginInfo> subpass_infos;
            subpass_infos.reserve(pass.subpasses.size());
            for (const RenderGraph::Impl::Pass::Subpass& subpass :
                 pass.subpasses) {
                detail::SubpassBeginInfo info;
                info.swapchain = subpass.write_swapchain;
                info.color_load_op = subpass.color_load_op;
                info.depth_load_op = subpass.depth_load_op;
                info.colors.reserve(subpass.colors.size());
                for (uint32_t resource : subpass.colors) {
                    info.colors.push_back(
                        graph.resources[resource].pointer);
                }
                info.inputs.reserve(subpass.inputs.size());
                for (uint32_t resource : subpass.inputs) {
                    info.inputs.push_back(
                        graph.resources[resource].pointer);
                }
                subpass_infos.push_back(std::move(info));
            }

            if (pass.write_swapchain) {
                const bool has_swapchain =
                    std::any_of(subpass_infos.begin(), subpass_infos.end(),
                                [](const detail::SubpassBeginInfo& info) {
                                    return info.swapchain;
                                });
                if (!has_swapchain) {
                    subpass_infos.front().swapchain = true;
                }
            }

            const bool rendering = graph.backend->beginMultiPass(
                command_buffer, subpass_infos, depth_attachment);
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

        const bool needs_multi_pass =
            color_attachments.size() > 1 ||
            (pass.write_swapchain && !color_attachments.empty());
        if (needs_multi_pass && graph.backend != nullptr) {
            detail::SubpassBeginInfo info;
            info.swapchain = pass.write_swapchain;
            info.colors = std::move(color_attachments);
            info.inputs = std::move(input_attachments);
            info.color_load_op = pass.color_load_op;
            info.depth_load_op = pass.depth_load_op;

            const bool rendering = graph.backend->beginMultiPass(
                command_buffer, std::span<const detail::SubpassBeginInfo>(
                                    &info, 1),
                depth_attachment);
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
            rendering = graph.backend->beginPass(
                command_buffer, pass.write_swapchain, first_color,
                depth_attachment, input_attachments, pass.color_load_op,
                pass.depth_load_op);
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
