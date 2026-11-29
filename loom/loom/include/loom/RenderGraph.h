#pragma once

#include <loom/Export.h>

#include <loom/Error.h>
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
class GraphValidator;
class PassExecutor;
class GraphDiagnostics;
}  // namespace detail

class LOOM_API RenderGraph {
public:
    ~RenderGraph();

    RenderGraph(RenderGraph&&) noexcept;
    RenderGraph& operator=(RenderGraph&&) noexcept;

    RenderGraph(const RenderGraph&) = delete;
    RenderGraph& operator=(const RenderGraph&) = delete;

    void clear();
    void addPass(std::string_view name,
                 std::function<void(PassBuilder&)> declare);
    uint32_t passCount() const noexcept;
    // Enables or disables execution and barrier planning for a pass. Disabled
    // passes keep their declared resources but are skipped by execute(). Takes
    // effect on the next compile()/frame.
    void setPassEnabled(uint32_t pass_index, bool enabled);
    bool compile();
    // Diagnostic message from the last failed compile()/execute().
    const std::string& lastError() const noexcept;
    void execute(CommandBuffer& command_buffer, const FrameParams& params,
                 std::span<const RenderItem> items,
                 DeletionQueue* deletion_queue = nullptr);

    // Supplies GPU culling output to submit policies for the next execute().
    // Pass an empty handle to disable the indirect path.
    void setIndirectDraw(BufferHandle commands, uint32_t stride,
                         bool enabled);

    // Supplies per-item world transforms to submit policies for the next
    // execute(). Pass an empty handle to disable.
    void setItemTransforms(BufferHandle transforms);

    // Device capabilities forwarded to SubmitContext for GPU-driven gating.
    void setSubmitCapabilities(bool multi_draw_indirect,
                               bool draw_indirect_first_instance);

    // Internal hook used by Renderer for passes marked compute_queue.
    using AsyncSubmitter = std::function<Expected<void, Error>(
        const std::function<void(CommandBuffer&)>& record)>;
    void setAsyncSubmitter(AsyncSubmitter submitter);

    // Invoked immediately before and after each pass executes.
    using PassTimingCallback =
        std::function<void(uint32_t pass_index, const std::string& name,
                           bool begin)>;
    void setPassTimingCallback(PassTimingCallback callback);

    // Headless graphs may render only to offscreen textures. Windowed graphs
    // require exactly one pass to call writeSwapchain().
    void setRequireSwapchain(bool required);

    std::string exportDot() const;
    std::string exportJson() const;

private:
    friend class PassBuilder;
    friend class detail::ResourceFactory;
    friend struct detail::PassBuilderState;
    friend class detail::GraphValidator;
    friend class detail::PassExecutor;
    friend class detail::GraphDiagnostics;

    struct Impl;

    explicit RenderGraph(std::unique_ptr<Impl> impl) noexcept;

    std::unique_ptr<Impl> impl_;
};

}  // namespace loom
