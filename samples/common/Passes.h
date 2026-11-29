#pragma once

#include <loom/Loom.h>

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

    // Optional MSAA resolve. When enabled and the resolved handle is empty,
    // the helper creates a single-sample target derived from the attachment
    // descriptor. The source color/depth attachments stay as declared above.
    bool             resolve_color = false;
    TextureHandle    resolved_color;
    bool             resolve_depth = false;
    TextureHandle    resolved_depth;
    DepthResolveMode depth_resolve_mode = DepthResolveMode::Average;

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
    TextureHandle resolved_color;
    TextureHandle resolved_depth;
};

// Declares one pass. The declaration callback runs immediately inside
// RenderGraph::addPass(), so the returned handles are filled in before this
// function returns.
inline CallbackPassResult addCallbackPass(RenderGraph& graph,
                                          CallbackPassDesc desc) {
    CallbackPassResult result{desc.color, desc.depth, desc.resolved_color,
                              desc.resolved_depth};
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
    const bool resolve_color = desc.resolve_color;
    const bool resolve_depth = desc.resolve_depth;
    const DepthResolveMode depth_resolve_mode = desc.depth_resolve_mode;
    const bool submit_items = desc.submit_items;
    const bool compute_queue = desc.compute_queue;
    const bool write_swapchain = desc.write_swapchain;
    const std::string name = desc.name;

    graph.addPass(
        name,
        [&result, reads, callback, camera, override_material, create_color,
         create_depth, color_desc, depth_desc, color_load_op, depth_load_op,
         resolve_color, resolve_depth, depth_resolve_mode, submit_items,
         compute_queue, write_swapchain,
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
            if (resolve_color && result.color) {
                if (!result.resolved_color) {
                    TextureDesc resolved_desc = color_desc;
                    resolved_desc.sample_count = 1;
                    result.resolved_color = builder.createTexture(
                        name + ".color_resolve", resolved_desc);
                }
                builder.resolve(ResourceHandle{result.color},
                                ResourceHandle{result.resolved_color});
            }
            if (resolve_depth && result.depth) {
                if (!result.resolved_depth) {
                    DepthDesc resolved_desc = depth_desc;
                    resolved_desc.sample_count = 1;
                    result.resolved_depth = builder.createDepth(
                        name + ".depth_resolve", resolved_desc);
                }
                builder.resolveDepth(ResourceHandle{result.depth},
                                     ResourceHandle{result.resolved_depth},
                                     depth_resolve_mode);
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
    bool             resolve_color = false;
    TextureHandle    resolved_color;
    bool             resolve_depth = false;
    TextureHandle    resolved_depth;
    DepthResolveMode depth_resolve_mode = DepthResolveMode::Average;
    std::optional<Camera> camera;
    MaterialHandle        override_material;
};

struct ScenePassResult {
    TextureHandle color;
    TextureHandle depth;
    TextureHandle resolved_color;
    TextureHandle resolved_depth;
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
    pass.resolve_color = desc.resolve_color;
    pass.resolved_color = desc.resolved_color;
    pass.resolve_depth = desc.resolve_depth;
    pass.resolved_depth = desc.resolved_depth;
    pass.depth_resolve_mode = desc.depth_resolve_mode;
    pass.camera = std::move(desc.camera);
    pass.override_material = desc.override_material;
    pass.submit_items = true;

    const CallbackPassResult result =
        addCallbackPass(graph, std::move(pass));
    return ScenePassResult{result.color, result.depth, result.resolved_color,
                           result.resolved_depth};
}

}  // namespace loom::samples
