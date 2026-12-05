#include <loom/internal/GraphInternal.h>

#include <algorithm>
#include <cstdio>
#include <set>
#include <vector>

namespace loom::detail {

bool GraphValidator::validate(RenderGraph::Impl& graph) {
    if (graph.structure_dirty) {
        if (!rebuildStructure(graph)) {
            graph.compiled = false;
            return false;
        }
        graph.structure_dirty = false;
    }

    graph.compiled = false;
    if (!graph.prepareBackendResources()) {
        const std::string message = "resource creation failed";
        std::fprintf(stderr, "loom: RenderGraph::compile: %s\n",
                     message.c_str());
        graph.last_error = message;
        return false;
    }

    graph.planBarriers();
    graph.compiled = true;
    return true;
}

bool GraphValidator::rebuildStructure(RenderGraph::Impl& graph) {
    graph.compiled = false;
    graph.execution_order.clear();
    for (RenderGraph::Impl::Pass& pass : graph.passes) {
        pass.dependencies.clear();
        pass.dependents.clear();
    }

    auto fail = [&graph](const std::string& message) {
        std::fprintf(stderr, "loom: RenderGraph::compile: %s\n", message.c_str());
        graph.compiled = false;
        graph.last_error = message;
        return false;
    };

    uint32_t swapchain_pass = RenderGraph::Impl::kInvalidResource;
    for (uint32_t index = 0; index < graph.passes.size(); ++index) {
        const RenderGraph::Impl::Pass& pass = graph.passes[index];
        if (pass.has_undeclared_resource) {
            return fail("pass '" + pass.name +
                        "' references a resource that belongs to no graph");
        }
        if (pass.write_swapchain) {
            if (swapchain_pass != RenderGraph::Impl::kInvalidResource) {
                return fail("more than one pass calls writeSwapchain()");
            }
            swapchain_pass = index;
        }
    }

    if (swapchain_pass == RenderGraph::Impl::kInvalidResource && graph.require_swapchain) {
        return fail("no pass calls writeSwapchain()");
    }

    for (uint32_t index = 0; index < graph.passes.size(); ++index) {
        const RenderGraph::Impl::Pass& pass = graph.passes[index];
        uint32_t color_resolves = 0;
        uint32_t depth_resolves = 0;
        for (const RenderGraph::Impl::Pass::Resolve& resolve :
             pass.resolves) {
            if (!pass.subpasses.empty()) {
                return fail("pass '" + pass.name +
                            "' cannot resolve with subpasses");
            }
            const RenderGraph::Impl::ResourceRecord& source =
                graph.resources[resolve.source];
            if (source.kind != RenderGraph::Impl::ResourceKind::Texture) {
                return fail("pass '" + pass.name +
                            "' resolve source must be a texture");
            }
            const uint32_t source_samples =
                source.is_depth
                    ? std::max(1u, source.depth_desc.sample_count)
                    : std::max(1u, source.texture_desc.sample_count);
            if (source_samples <= 1) {
                return fail("pass '" + pass.name +
                            "' resolve source must be multisampled");
            }

            if (resolve.depth) {
                if (!source.is_depth) {
                    return fail("pass '" + pass.name +
                                "' depth resolve source must be a depth "
                                "texture");
                }
                if (++depth_resolves > 1) {
                    return fail("pass '" + pass.name +
                                "' declares more than one depth resolve");
                }
                if (resolve.target_swapchain) {
                    return fail("pass '" + pass.name +
                                "' depth resolve cannot target the "
                                "swapchain");
                }
                const RenderGraph::Impl::ResourceRecord& target =
                    graph.resources[resolve.target];
                if (target.kind !=
                        RenderGraph::Impl::ResourceKind::Texture ||
                    !target.is_depth ||
                    std::max(1u, target.depth_desc.sample_count) > 1) {
                    return fail("pass '" + pass.name +
                                "' depth resolve target must be a "
                                "single-sample depth texture");
                }
                if (target.depth_desc.format != source.depth_desc.format) {
                    return fail("pass '" + pass.name +
                                "' depth resolve source/target formats "
                                "must match");
                }
            } else {
                if (source.is_depth) {
                    return fail("pass '" + pass.name +
                                "' color resolve source must be a color "
                                "texture");
                }
                if (++color_resolves > 1) {
                    return fail("pass '" + pass.name +
                                "' declares more than one color resolve");
                }
                uint32_t color_attachment_count = 0;
                for (uint32_t resource : pass.writes) {
                    const RenderGraph::Impl::ResourceRecord& record =
                        graph.resources[resource];
                    if (record.kind ==
                            RenderGraph::Impl::ResourceKind::Texture &&
                        !record.is_depth) {
                        ++color_attachment_count;
                    }
                }
                if (color_attachment_count != 1) {
                    return fail("pass '" + pass.name +
                                "' resolve requires exactly one color "
                                "attachment");
                }
                if (!resolve.target_swapchain) {
                    if (pass.write_swapchain) {
                        return fail("pass '" + pass.name +
                                    "' must use resolveSwapchain() when "
                                    "resolving to the swapchain");
                    }
                    const RenderGraph::Impl::ResourceRecord& target =
                        graph.resources[resolve.target];
                    if (target.kind !=
                            RenderGraph::Impl::ResourceKind::Texture ||
                        target.is_depth ||
                        std::max(1u, target.texture_desc.sample_count) > 1) {
                        return fail("pass '" + pass.name +
                                    "' resolve target must be a "
                                    "single-sample color texture");
                    }
                    if (target.texture_desc.format !=
                        source.texture_desc.format) {
                        return fail("pass '" + pass.name +
                                    "' resolve source/target formats must "
                                    "match");
                    }
                }
            }

            for (uint32_t resource : pass.writes) {
                const RenderGraph::Impl::ResourceRecord& record =
                    graph.resources[resource];
                if (record.kind !=
                    RenderGraph::Impl::ResourceKind::Texture) {
                    continue;
                }
                const uint32_t record_samples =
                    record.is_depth
                        ? std::max(1u, record.depth_desc.sample_count)
                        : std::max(1u, record.texture_desc.sample_count);
                if (record_samples != source_samples) {
                    return fail("pass '" + pass.name +
                                "' resolve source sample count must match "
                                "all attachments");
                }
            }
        }
        if (!pass.subpasses.empty()) {
            bool depth_multisampled = false;
            for (uint32_t resource : pass.writes) {
                const RenderGraph::Impl::ResourceRecord& record =
                    graph.resources[resource];
                if (record.kind ==
                        RenderGraph::Impl::ResourceKind::Texture &&
                    record.is_depth &&
                    std::max(1u, record.depth_desc.sample_count) > 1) {
                    depth_multisampled = true;
                }
            }
            for (const RenderGraph::Impl::Pass::Subpass& subpass :
                 pass.subpasses) {
                uint32_t color_samples = 0;
                uint32_t color_resource =
                    RenderGraph::Impl::kInvalidResource;
                for (uint32_t resource : subpass.colors) {
                    const RenderGraph::Impl::ResourceRecord& record =
                        graph.resources[resource];
                    if (record.kind !=
                            RenderGraph::Impl::ResourceKind::Texture ||
                        record.is_depth) {
                        continue;
                    }
                    const uint32_t samples =
                        std::max(1u, record.texture_desc.sample_count);
                    if (color_samples == 0) {
                        color_samples = samples;
                        color_resource = resource;
                    } else if (samples != color_samples) {
                        return fail("pass '" + pass.name +
                                    "' subpass color sample counts must match");
                    }
                }
                if (subpass.resolve_color != ~0u) {
                    if (color_resource ==
                        RenderGraph::Impl::kInvalidResource) {
                        return fail("pass '" + pass.name +
                                    "' resolve_color requires a color "
                                    "attachment");
                    }
                    const RenderGraph::Impl::ResourceRecord& source =
                        graph.resources[color_resource];
                    if (std::max(1u, source.texture_desc.sample_count) <= 1) {
                        return fail("pass '" + pass.name +
                                    "' resolve_color source must be "
                                    "multisampled");
                    }
                    const RenderGraph::Impl::ResourceRecord& target =
                        graph.resources[subpass.resolve_color];
                    if (target.kind !=
                            RenderGraph::Impl::ResourceKind::Texture ||
                        target.is_depth ||
                        std::max(1u, target.texture_desc.sample_count) > 1) {
                        return fail("pass '" + pass.name +
                                    "' resolve_color target must be a "
                                    "single-sample color texture");
                    }
                    if (target.texture_desc.format !=
                        source.texture_desc.format) {
                        return fail("pass '" + pass.name +
                                    "' resolve_color source/target formats "
                                    "must match");
                    }
                }
                if (subpass.resolve_depth != ~0u) {
                    if (!depth_multisampled) {
                        return fail("pass '" + pass.name +
                                    "' resolve_depth requires a multisampled "
                                    "depth attachment");
                    }
                    const RenderGraph::Impl::ResourceRecord& target =
                        graph.resources[subpass.resolve_depth];
                    if (target.kind !=
                            RenderGraph::Impl::ResourceKind::Texture ||
                        !target.is_depth ||
                        std::max(1u, target.depth_desc.sample_count) > 1) {
                        return fail("pass '" + pass.name +
                                    "' resolve_depth target must be a "
                                    "single-sample depth texture");
                    }
                }
            }
        }
    }

    std::vector<std::set<uint32_t>> edges(graph.passes.size());
    std::vector<uint32_t> indegree(graph.passes.size(), 0);

    for (uint32_t resource = 0; resource < graph.resources.size(); ++resource) {
        std::vector<uint32_t> writers;
        struct Reader {
            uint32_t index;
            bool     cross_frame;
        };
        std::vector<Reader> readers;
        for (uint32_t pass_index = 0; pass_index < graph.passes.size();
             ++pass_index) {
            const RenderGraph::Impl::Pass& pass = graph.passes[pass_index];
            const bool writes =
                std::find(pass.writes.begin(), pass.writes.end(), resource) !=
                    pass.writes.end() ||
                std::find(pass.read_writes.begin(), pass.read_writes.end(),
                          resource) != pass.read_writes.end() ||
                std::find(pass.storage_writes.begin(),
                          pass.storage_writes.end(),
                          resource) != pass.storage_writes.end();
            const bool reads =
                std::find(pass.reads.begin(), pass.reads.end(), resource) !=
                    pass.reads.end() ||
                std::find(pass.read_writes.begin(), pass.read_writes.end(),
                          resource) != pass.read_writes.end();
            if (writes) {
                writers.push_back(pass_index);
            }
            if (reads) {
                const bool cross_frame =
                    std::find(pass.cross_frame_reads.begin(),
                              pass.cross_frame_reads.end(),
                              resource) != pass.cross_frame_reads.end();
                readers.push_back({pass_index, cross_frame});
            }
        }

        for (uint32_t writer : writers) {
            for (const Reader& reader : readers) {
                // Cross-frame reads depend on the previous frame's writer, not
                // on this frame's, so they do not create an ordering edge.
                if (writer == reader.index || reader.cross_frame) {
                    continue;
                }
                if (edges[writer].insert(reader.index).second) {
                    ++indegree[reader.index];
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

    // Async compute passes are submitted outside the graphics command buffer
    // and only synchronize compute -> graphics. A same-frame dependency on a
    // graphics pass would require a graphics -> compute wait, so reject it and
    // require such data to come from a previous frame.
    for (uint32_t pass_index = 0; pass_index < graph.passes.size();
         ++pass_index) {
        const RenderGraph::Impl::Pass& pass = graph.passes[pass_index];
        if (!pass.compute_queue) {
            continue;
        }
        for (uint32_t dependency : pass.dependencies) {
            if (!graph.passes[dependency].compute_queue) {
                return fail("async compute pass '" + pass.name +
                            "' depends on graphics pass '" +
                            graph.passes[dependency].name +
                            "'; async passes may only use previous-frame data");
            }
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

    graph.prepareRenderInfo();
    return true;
}

}  // namespace loom::detail
