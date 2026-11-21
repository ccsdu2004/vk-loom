#include <loom/internal/GraphInternal.h>

#include <algorithm>
#include <sstream>
#include <string>

namespace loom::detail {
namespace {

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
        case detail::GraphResourceUsage::ShaderReadWrite:
            return "shader_read_write";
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

std::string GraphDiagnostics::exportDot(
    const RenderGraph::Impl& graph) {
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
            const RenderGraph::Impl::Pass& pass = graph.passes[pass_index];
            const bool writes =
                std::find(pass.writes.begin(), pass.writes.end(), index) !=
                    pass.writes.end() ||
                std::find(pass.read_writes.begin(), pass.read_writes.end(),
                          index) != pass.read_writes.end() ||
                std::find(pass.storage_writes.begin(),
                          pass.storage_writes.end(),
                          index) != pass.storage_writes.end();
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

    for (const RenderGraph::Impl::Barrier& barrier : graph.barriers) {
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


std::string GraphDiagnostics::exportJson(
    const RenderGraph::Impl& graph) {
    std::ostringstream out;
    out << "{\n";
    out << "  \"passes\": [\n";
    for (uint32_t index = 0; index < graph.passes.size(); ++index) {
        const RenderGraph::Impl::Pass& pass = graph.passes[index];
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
        const RenderGraph::Impl::ResourceRecord& resource = graph.resources[index];
        const auto [first_use, last_use] = graph.resourceLifetime(index);
        out << "    {\"name\": \"" << escapeJson(resource.name)
            << "\", \"kind\": \""
            << (resource.kind == RenderGraph::Impl::ResourceKind::Texture ? "texture"
                                                             : "buffer")
            << "\", \"first_use\": " << first_use
            << ", \"last_use\": " << last_use << "}";
        if (index + 1 != graph.resources.size()) {
            out << ",";
        }
        out << "\n";
    }
    out << "  ],\n";

    uint32_t swapchain_pass = RenderGraph::Impl::kInvalidResource;
    for (uint32_t index = 0; index < graph.passes.size(); ++index) {
        if (graph.passes[index].write_swapchain) {
            swapchain_pass = index;
            break;
        }
    }

    out << "  \"swapchain_pass\": "
        << (swapchain_pass == RenderGraph::Impl::kInvalidResource
                ? "-1"
                : std::to_string(swapchain_pass))
        << ",\n";
    out << "  \"present\": "
        << (swapchain_pass == RenderGraph::Impl::kInvalidResource ? "false"
                                                                  : "true")
        << ",\n";
    out << "  \"barriers\": [\n";
    for (size_t index = 0; index < graph.barriers.size(); ++index) {
        const RenderGraph::Impl::Barrier& barrier = graph.barriers[index];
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

}  // namespace loom::detail
