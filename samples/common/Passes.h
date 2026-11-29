#pragma once

#include <loom/Loom.h>
#include <loom_ext/effex/Effects.h>

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Small composition-based pass helpers for samples. These are intentionally
// declarative wrappers around RenderGraph::addPass(): they do not add a pass
// base class, global registry, or hidden resource ownership. Every read/write
// and load op remains explicit in the descriptor.
namespace loom::samples {

struct CallbackPassDesc {
    std::string name;

    // Existing attachment handles. When create_color/create_depth is set and
    // the handle is empty, the helper creates the resource inside declare().
    TextureHandle color;
    TextureDesc   color_desc;
    bool          create_color = false;
    TextureHandle depth;
    DepthDesc     depth_desc;
    bool          create_depth = false;

    std::vector<TextureHandle> reads;
    LoadOp color_load_op = LoadOp::Clear;
    LoadOp depth_load_op = LoadOp::Clear;

    // Optional pass camera, submit batch, and compute-queue routing.
    std::optional<Camera> camera;
    MaterialHandle        override_material;
    bool                  submit_items = false;
    bool                  compute_queue = false;

    // When write_swapchain is true the pass becomes the graph's present
    // source. It must not also declare a color attachment.
    bool write_swapchain = false;

    std::function<void(CommandBuffer&, const FrameParams&)> callback;
};

struct CallbackPassResult {
    TextureHandle color;
    TextureHandle depth;
};

// Declares one pass. The declaration callback runs immediately inside
// RenderGraph::addPass(), so the returned handles are filled in before this
// function returns.
inline CallbackPassResult addCallbackPass(RenderGraph& graph,
                                          CallbackPassDesc desc) {
    CallbackPassResult result{desc.color, desc.depth};
    if (desc.name.empty()) {
        return result;
    }

    std::vector<TextureHandle> reads = std::move(desc.reads);
    std::function<void(CommandBuffer&, const FrameParams&)> callback =
        std::move(desc.callback);
    std::optional<Camera> camera = std::move(desc.camera);
    const MaterialHandle override_material = desc.override_material;
    const bool create_color = desc.create_color;
    const bool create_depth = desc.create_depth;
    const TextureDesc color_desc = desc.color_desc;
    const DepthDesc depth_desc = desc.depth_desc;
    const LoadOp color_load_op = desc.color_load_op;
    const LoadOp depth_load_op = desc.depth_load_op;
    const bool submit_items = desc.submit_items;
    const bool compute_queue = desc.compute_queue;
    const bool write_swapchain = desc.write_swapchain;
    const std::string name = desc.name;

    graph.addPass(
        name,
        [&result, reads, callback, camera, override_material, create_color,
         create_depth, color_desc, depth_desc, color_load_op, depth_load_op,
         submit_items, compute_queue, write_swapchain,
         name](PassBuilder& builder) {
            for (const TextureHandle& read : reads) {
                builder.read(ResourceHandle{read});
            }
            if (!result.color && create_color) {
                result.color =
                    builder.createTexture(name + ".color", color_desc);
            }
            if (!result.depth && create_depth) {
                result.depth = builder.createDepth(name + ".depth", depth_desc);
            }
            if (write_swapchain) {
                builder.writeSwapchain();
            } else if (result.color) {
                builder.write(ResourceHandle{result.color});
            }
            if (result.depth) {
                builder.write(ResourceHandle{result.depth});
            }
            builder.setLoadOp(color_load_op, depth_load_op);
            if (compute_queue) {
                builder.setComputeQueue();
            }
            if (camera.has_value()) {
                builder.setCamera(*camera);
            }
            if (callback) {
                builder.setCallback(callback);
            }
            if (submit_items) {
                builder.submitItems(override_material);
            }
        });

    return result;
}

struct ScenePassDesc {
    std::string name;
    TextureDesc color_desc;
    DepthDesc   depth_desc;
    TextureHandle color;
    TextureHandle depth;
    std::vector<TextureHandle> reads;
    LoadOp color_load_op = LoadOp::Clear;
    LoadOp depth_load_op = LoadOp::Clear;
    std::optional<Camera> camera;
    MaterialHandle        override_material;
};

struct ScenePassResult {
    TextureHandle color;
    TextureHandle depth;
};

// Convenience factory for the common "color + depth + submitItems" pass.
inline ScenePassResult addScenePass(RenderGraph& graph, ScenePassDesc desc) {
    CallbackPassDesc pass;
    pass.name = std::move(desc.name);
    pass.color = desc.color;
    pass.color_desc = desc.color_desc;
    pass.create_color = !desc.color;
    pass.depth = desc.depth;
    pass.depth_desc = desc.depth_desc;
    pass.create_depth = !desc.depth;
    pass.reads = std::move(desc.reads);
    pass.color_load_op = desc.color_load_op;
    pass.depth_load_op = desc.depth_load_op;
    pass.camera = std::move(desc.camera);
    pass.override_material = desc.override_material;
    pass.submit_items = true;

    const CallbackPassResult result =
        addCallbackPass(graph, std::move(pass));
    return ScenePassResult{result.color, result.depth};
}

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
