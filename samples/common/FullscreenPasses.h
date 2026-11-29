#pragma once

#include "Passes.h"

#include <loom_ext/effex/Effects.h>

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace loom::samples {

struct FullscreenPassDesc {
    std::string name;
    effex::FullscreenEffect* effect = nullptr;

    std::vector<TextureHandle> reads;
    // Existing output handle. When empty and write_swapchain is false the
    // helper creates a texture from write_desc and returns it.
    TextureHandle write;
    TextureDesc   write_desc;
    bool          write_swapchain = false;
    LoadOp        load_op = LoadOp::Clear;

    // Per-frame texture/uniform updates before the fullscreen draw.
    std::function<void(effex::FullscreenEffect&)> prepare;
    // Optional commands after the fullscreen draw (for example a UI overlay).
    std::function<void(CommandBuffer&)> after_draw;
};

// Declares a fullscreen-effect pass. Returns the color target handle, or an
// empty handle when the pass writes the swapchain.
inline TextureHandle addFullscreenPass(RenderGraph& graph,
                                       FullscreenPassDesc desc) {
    if (desc.effect == nullptr) {
        return {};
    }

    CallbackPassDesc pass;
    pass.name = std::move(desc.name);
    pass.reads = std::move(desc.reads);
    pass.color = desc.write;
    pass.color_desc = desc.write_desc;
    pass.create_color = !desc.write && !desc.write_swapchain;
    pass.write_swapchain = desc.write_swapchain;
    pass.color_load_op = desc.load_op;

    effex::FullscreenEffect* effect = desc.effect;
    std::function<void(effex::FullscreenEffect&)> prepare =
        std::move(desc.prepare);
    std::function<void(CommandBuffer&)> after_draw = std::move(desc.after_draw);
    pass.callback = [effect, prepare, after_draw](CommandBuffer& command_buffer,
                                                  const FrameParams&) {
        if (prepare) {
            prepare(*effect);
        }
        effect->draw(command_buffer);
        if (after_draw) {
            after_draw(command_buffer);
        }
    };

    const CallbackPassResult result =
        addCallbackPass(graph, std::move(pass));
    return result.color;
}

}  // namespace loom::samples
