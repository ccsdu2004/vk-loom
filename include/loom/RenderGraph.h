#pragma once

#include <loom/FrameContext.h>
#include <loom/PassBuilder.h>
#include <loom/RenderItem.h>

#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace loom {

namespace detail {
struct PassBuilderState;
class ResourceFactory;
}  // namespace detail

class RenderGraph {
public:
    ~RenderGraph();

    RenderGraph(RenderGraph&&) noexcept;
    RenderGraph& operator=(RenderGraph&&) noexcept;

    RenderGraph(const RenderGraph&) = delete;
    RenderGraph& operator=(const RenderGraph&) = delete;

    void clear();
    void addPass(std::string_view name,
                 std::function<void(PassBuilder&)> declare);
    bool compile();
    void execute(CommandBuffer& command_buffer, const FrameParams& params,
                 std::span<const RenderItem> items);

    std::string exportDot() const;
    std::string exportJson() const;

private:
    friend class PassBuilder;
    friend class detail::ResourceFactory;
    friend struct detail::PassBuilderState;

    struct Impl;

    explicit RenderGraph(std::unique_ptr<Impl> impl) noexcept;

    std::unique_ptr<Impl> impl_;
};

}  // namespace loom
