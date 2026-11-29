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

    std::vector<std::set<uint32_t>> edges(graph.passes.size());
    std::vector<uint32_t> indegree(graph.passes.size(), 0);

    for (uint32_t resource = 0; resource < graph.resources.size(); ++resource) {
        std::vector<uint32_t> writers;
        std::vector<uint32_t> readers;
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
