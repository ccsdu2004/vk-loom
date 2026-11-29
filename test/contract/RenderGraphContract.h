#pragma once

#include <gtest/gtest.h>

#include <loom/Loom.h>
#include <loom/internal/Buffer.h>
#include <loom/internal/RenderGraphBackend.h>
#include <loom/internal/ResourceFactory.h>
#include <loom/internal/Texture.h>
#include <loom/policy/SubmitPolicy.h>

#include <glm/glm.hpp>

#include <concepts>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <vector>

namespace {

template <typename T>
concept HasPassBuilderApi = requires(T& builder, std::string_view name,
                                     loom::TextureDesc texture,
                                     loom::DepthDesc depth,
                                     loom::BufferDesc buffer,
                                     loom::ResourceHandle resource,
                                     loom::MaterialHandle material,
                                     const loom::Camera& camera) {
    { builder.createTexture(name, texture) } -> std::same_as<loom::TextureHandle>;
    { builder.createDepth(name, depth) } -> std::same_as<loom::TextureHandle>;
    { builder.createBuffer(name, buffer) } -> std::same_as<loom::BufferHandle>;
    builder.read(resource);
    builder.write(resource);
    builder.readWrite(resource);
    builder.writeSwapchain();
    builder.resolve(resource, resource);
    builder.resolveDepth(resource, resource);
    builder.resolveSwapchain(resource);
    builder.submitItems(material);
    builder.setCamera(camera);
    builder.setCallback(std::function<void(loom::CommandBuffer&,
                                           const loom::FrameParams&)>{});
};

template <typename T>
concept HasRenderGraphApi = requires(T& graph, std::string_view name,
                                     std::function<void(loom::PassBuilder&)> declare,
                                     loom::CommandBuffer& command_buffer,
                                     const loom::FrameParams& params,
                                     std::span<const loom::RenderItem> items) {
    graph.clear();
    graph.addPass(name, declare);
    { graph.passCount() } -> std::same_as<uint32_t>;
    graph.setPassEnabled(0u, false);
    { graph.compile() } -> std::same_as<bool>;
    graph.execute(command_buffer, params, items);
    { graph.exportDot() } -> std::same_as<std::string>;
    { graph.exportJson() } -> std::same_as<std::string>;
};

class NullCommandBuffer final : public loom::CommandBuffer {
public:
    void bindVertexBuffer(uint32_t binding, loom::BufferHandle buffer,
                          uint64_t offset) override {
        (void)binding;
        (void)buffer;
        (void)offset;
    }

    void bindIndexBuffer(loom::BufferHandle buffer, uint64_t offset) override {
        (void)buffer;
        (void)offset;
    }

    void bindInstanceBuffer(uint32_t binding, loom::BufferHandle buffer,
                            uint64_t offset) override {
        (void)binding;
        (void)buffer;
        (void)offset;
    }

    void bindMaterial(loom::MaterialHandle material) override {
        (void)material;
    }

    void bindMaterial(loom::MaterialHandle material,
                      const loom::VertexLayout& layout) override {
        (void)material;
        (void)layout;
    }

    void draw(uint32_t vertex_count, uint32_t instance_count,
              uint32_t first_vertex, uint32_t first_instance) override {
        (void)vertex_count;
        (void)instance_count;
        (void)first_vertex;
        (void)first_instance;
    }

    void drawIndexed(uint32_t index_count, uint32_t instance_count,
                     uint32_t first_index, int32_t vertex_offset,
                     uint32_t first_instance) override {
        (void)index_count;
        (void)instance_count;
        (void)first_index;
        (void)vertex_offset;
        (void)first_instance;
    }

    void setViewport(const loom::Viewport& viewport) override {
        (void)viewport;
    }

    void setViewports(std::span<const loom::Viewport> viewports) override {
        (void)viewports;
    }

    void setScissor(const loom::Rect2D& scissor) override { (void)scissor; }
    void setStencilReference(uint32_t) override {}

    void setScissors(std::span<const loom::Rect2D> scissors) override {
        (void)scissors;
    }

    void debugMarkerBegin(const char* name, glm::vec4 color) override {
        (void)name;
        (void)color;
    }

    void debugMarkerEnd() override {}

    loom::EscapeHatch escapeHatch() noexcept override { return {}; }
};

class CountingSubmitPolicy final : public loom::SubmitPolicy {
public:
    const char* name() const noexcept override {
        return "CountingSubmitPolicy";
    }

    void submit(const loom::SubmitContext& context) override {
        ++calls;
        items += context.items.size();
        last_override = context.override_material;
        indirect_commands = context.indirect_commands;
        indirect_stride = context.indirect_stride;
        gpu_culled = context.gpu_culled;
    }

    int calls = 0;
    size_t items = 0;
    loom::MaterialHandle last_override;
    loom::BufferHandle indirect_commands;
    uint32_t indirect_stride = 0;
    bool gpu_culled = false;
};

class RecordingGraphBackend final : public loom::detail::RenderGraphBackend {
public:
    struct Transition {
        const void* token = nullptr;
        bool        buffer = false;
        loom::detail::GraphResourceUsage from =
            loom::detail::GraphResourceUsage::Undefined;
        loom::detail::GraphResourceUsage to =
            loom::detail::GraphResourceUsage::Undefined;
    };

    struct PassBegin {
        bool                     swapchain = false;
        const void*              color = nullptr;
        const void*              depth = nullptr;
        std::vector<const void*> inputs;
        loom::LoadOp             color_load_op = loom::LoadOp::Clear;
        loom::LoadOp             depth_load_op = loom::LoadOp::Clear;
        bool                     has_resolve = false;
        const void*              resolve_source = nullptr;
        const void*              resolve_target = nullptr;
        bool                     resolve_swapchain = false;
        bool                     has_depth_resolve = false;
        const void*              depth_resolve_source = nullptr;
        const void*              depth_resolve_target = nullptr;
        loom::DepthResolveMode   depth_resolve_mode =
            loom::DepthResolveMode::Average;
    };

    struct MultiPassBegin {
        std::vector<loom::detail::SubpassBeginInfo> subpasses;
        const void*                                 depth = nullptr;
    };


    bool createTexture(const void* token,
                       const loom::TextureDesc&) override {
        ++textures_created;
        tokens.push_back(token);
        return true;
    }

    bool createDepth(const void* token, const loom::DepthDesc&) override {
        ++textures_created;
        tokens.push_back(token);
        return true;
    }

    bool createBuffer(const void* token,
                      const loom::BufferDesc&) override {
        ++buffers_created;
        tokens.push_back(token);
        return true;
    }

    bool importTexture(const void* token) override {
        ++imported_textures;
        tokens.push_back(token);
        return true;
    }

    bool importBuffer(const void* token) override {
        ++imported_buffers;
        tokens.push_back(token);
        return true;
    }

    void destroyTexture(const void* token) noexcept override {
        ++textures_destroyed;
        tokens.push_back(token);
    }

    void destroyBuffer(const void* token) noexcept override {
        ++buffers_destroyed;
        tokens.push_back(token);
    }

    void transition(loom::CommandBuffer&, const void* token, bool buffer,
                    loom::detail::GraphResourceUsage from,
                    loom::detail::GraphResourceUsage to) override {
        transitions.push_back(Transition{token, buffer, from, to});
    }

    loom::detail::GraphResourceUsage lastUsage(
        const void* token, bool is_buffer) const override {
        (void)is_buffer;
        const auto found = last_usages.find(token);
        return found == last_usages.end()
                   ? loom::detail::GraphResourceUsage::Undefined
                   : found->second;
    }

    bool beginPass(loom::CommandBuffer&, bool swapchain, const void* color,
                   const void* depth,
                   std::span<const void*> input_attachments,
                   loom::LoadOp color_load_op,
                   loom::LoadOp depth_load_op,
                   const loom::detail::PassResolveInfo* resolve) override {
        PassBegin begin;
        begin.swapchain = swapchain;
        begin.color = color;
        begin.depth = depth;
        begin.inputs.assign(input_attachments.begin(),
                            input_attachments.end());
        begin.color_load_op = color_load_op;
        begin.depth_load_op = depth_load_op;
        if (resolve != nullptr) {
            begin.has_resolve = true;
            begin.resolve_source = resolve->source;
            begin.resolve_target = resolve->target;
            begin.resolve_swapchain = resolve->swapchain;
            if (resolve->depth_source != nullptr) {
                begin.has_depth_resolve = true;
                begin.depth_resolve_source = resolve->depth_source;
                begin.depth_resolve_target = resolve->depth_target;
                begin.depth_resolve_mode = resolve->depth_mode;
            }
        }
        pass_begins.push_back(std::move(begin));
        return true;
    }

    bool beginMultiPass(
        loom::CommandBuffer&,
        std::span<const loom::detail::SubpassBeginInfo> subpasses,
        const void* depth) override {
        multi_pass_begins.push_back(MultiPassBegin{
            std::vector<loom::detail::SubpassBeginInfo>(subpasses.begin(),
                                                        subpasses.end()),
            depth});
        return true;
    }

    int textures_created = 0;
    int textures_destroyed = 0;
    int buffers_created = 0;
    int buffers_destroyed = 0;
    int imported_textures = 0;
    int imported_buffers = 0;
    std::vector<const void*> tokens;
    std::vector<Transition> transitions;
    std::unordered_map<const void*, loom::detail::GraphResourceUsage>
        last_usages;
    std::vector<PassBegin> pass_begins;
    std::vector<MultiPassBegin> multi_pass_begins;
};

loom::RenderGraph makeGraph(CountingSubmitPolicy& policy,
                            loom::detail::RenderGraphBackend* backend = nullptr) {
    return loom::detail::ResourceFactory::makeRenderGraph(policy, backend);
}

}  // namespace

TEST(PassBuilder, CannotOutliveDeclarationCallback) {
    static_assert(!std::is_copy_constructible_v<loom::PassBuilder>);
    static_assert(!std::is_copy_assignable_v<loom::PassBuilder>);
    static_assert(!std::is_move_constructible_v<loom::PassBuilder>);
    static_assert(!std::is_move_assignable_v<loom::PassBuilder>);
    EXPECT_TRUE(true);
}

TEST(PassBuilder, ApiIsDeclared) {
    static_assert(HasPassBuilderApi<loom::PassBuilder>);
    EXPECT_TRUE(true);
}

TEST(RenderGraph, ApiIsDeclared) {
    static_assert(HasRenderGraphApi<loom::RenderGraph>);
    EXPECT_TRUE(true);
}

TEST(RenderGraph, AddPassRunsDeclarationOnce) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);

    int declarations = 0;
    graph.addPass("forward", [&declarations](loom::PassBuilder& builder) {
        ++declarations;
        const loom::TextureHandle color =
            builder.createTexture("color", loom::TextureDesc{});
        builder.write(loom::ResourceHandle{color});
        builder.writeSwapchain();
    });

    EXPECT_EQ(declarations, 1);
    EXPECT_TRUE(graph.compile());
    EXPECT_EQ(declarations, 1);
}

TEST(RenderGraph, DisabledPassSkipsCallbackAndBarriers) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);
    NullCommandBuffer command_buffer;

    int forward_callbacks = 0;
    int extra_callbacks = 0;
    graph.addPass("forward", [&forward_callbacks](loom::PassBuilder& builder) {
        builder.writeSwapchain();
        builder.setCallback(
            [&forward_callbacks](loom::CommandBuffer&,
                                 const loom::FrameParams&) {
                ++forward_callbacks;
            });
    });
    graph.addPass("extra", [&extra_callbacks](loom::PassBuilder& builder) {
        builder.setCallback(
            [&extra_callbacks](loom::CommandBuffer&,
                               const loom::FrameParams&) {
                ++extra_callbacks;
            });
    });

    EXPECT_EQ(graph.passCount(), 2u);
    EXPECT_TRUE(graph.compile());
    const loom::FrameParams params;
    graph.execute(command_buffer, params, {});
    EXPECT_EQ(forward_callbacks, 1);
    EXPECT_EQ(extra_callbacks, 1);

    graph.setPassEnabled(1, false);
    EXPECT_TRUE(graph.compile());
    graph.execute(command_buffer, params, {});
    EXPECT_EQ(forward_callbacks, 2);
    EXPECT_EQ(extra_callbacks, 1);

    graph.setPassEnabled(1, true);
    EXPECT_TRUE(graph.compile());
    graph.execute(command_buffer, params, {});
    EXPECT_EQ(forward_callbacks, 3);
    EXPECT_EQ(extra_callbacks, 2);
}

TEST(RenderGraph, RejectsResolveFromSingleSampleSource) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);

    graph.addPass("forward", [](loom::PassBuilder& builder) {
        const loom::TextureHandle color = builder.createTexture(
            "color", loom::TextureDesc{.width = 64, .height = 64});
        const loom::TextureHandle target = builder.createTexture(
            "target", loom::TextureDesc{.width = 64, .height = 64});
        builder.resolve(loom::ResourceHandle{color},
                        loom::ResourceHandle{target});
        builder.writeSwapchain();
    });

    EXPECT_FALSE(graph.compile());
}

TEST(RenderGraph, ForwardsResolveToBackend) {
    CountingSubmitPolicy policy;
    RecordingGraphBackend backend;
    auto graph = makeGraph(policy, &backend);
    NullCommandBuffer command_buffer;

    loom::TextureHandle resolved;
    graph.addPass("msaa", [&resolved](loom::PassBuilder& builder) {
        const loom::TextureHandle color = builder.createTexture(
            "color",
            loom::TextureDesc{.width = 64, .height = 64, .sample_count = 4});
        const loom::TextureHandle depth = builder.createDepth(
            "depth",
            loom::DepthDesc{.width = 64, .height = 64, .sample_count = 4});
        resolved = builder.createTexture(
            "resolved", loom::TextureDesc{.width = 64, .height = 64});
        builder.write(loom::ResourceHandle{color});
        builder.write(loom::ResourceHandle{depth});
        builder.resolve(loom::ResourceHandle{color},
                        loom::ResourceHandle{resolved});
    });
    graph.addPass("present", [&resolved](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{resolved});
        builder.writeSwapchain();
    });

    ASSERT_TRUE(graph.compile());
    graph.execute(command_buffer, loom::FrameParams{}, {});
    ASSERT_GE(backend.pass_begins.size(), 1u);
    EXPECT_TRUE(backend.pass_begins[0].has_resolve);
    EXPECT_FALSE(backend.pass_begins[0].resolve_swapchain);
    EXPECT_EQ(backend.pass_begins[0].resolve_target, resolved.get());
}

TEST(RenderGraph, ForwardsSwapchainResolveToBackend) {
    CountingSubmitPolicy policy;
    RecordingGraphBackend backend;
    auto graph = makeGraph(policy, &backend);
    NullCommandBuffer command_buffer;

    graph.addPass("msaa", [](loom::PassBuilder& builder) {
        const loom::TextureHandle color = builder.createTexture(
            "color",
            loom::TextureDesc{.width = 64, .height = 64, .sample_count = 4});
        const loom::TextureHandle depth = builder.createDepth(
            "depth",
            loom::DepthDesc{.width = 64, .height = 64, .sample_count = 4});
        builder.write(loom::ResourceHandle{color});
        builder.write(loom::ResourceHandle{depth});
        builder.resolveSwapchain(loom::ResourceHandle{color});
    });

    ASSERT_TRUE(graph.compile());
    graph.execute(command_buffer, loom::FrameParams{}, {});
    ASSERT_GE(backend.pass_begins.size(), 1u);
    EXPECT_TRUE(backend.pass_begins[0].has_resolve);
    EXPECT_TRUE(backend.pass_begins[0].resolve_swapchain);
    EXPECT_EQ(backend.pass_begins[0].resolve_target, nullptr);
}

TEST(RenderGraph, ForwardsDepthResolveToBackend) {
    CountingSubmitPolicy policy;
    RecordingGraphBackend backend;
    auto graph = makeGraph(policy, &backend);
    NullCommandBuffer command_buffer;

    loom::TextureHandle resolved_color;
    loom::TextureHandle resolved_depth;
    graph.addPass("msaa", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle color = builder.createTexture(
            "color",
            loom::TextureDesc{.width = 64, .height = 64, .sample_count = 4});
        const loom::TextureHandle depth = builder.createDepth(
            "depth",
            loom::DepthDesc{.width = 64, .height = 64, .sample_count = 4});
        resolved_color = builder.createTexture(
            "resolved_color",
            loom::TextureDesc{.width = 64, .height = 64});
        resolved_depth = builder.createDepth(
            "resolved_depth",
            loom::DepthDesc{.width = 64, .height = 64});
        builder.write(loom::ResourceHandle{color});
        builder.write(loom::ResourceHandle{depth});
        builder.resolve(loom::ResourceHandle{color},
                        loom::ResourceHandle{resolved_color});
        builder.resolveDepth(loom::ResourceHandle{depth},
                             loom::ResourceHandle{resolved_depth},
                             loom::DepthResolveMode::Min);
    });
    graph.addPass("present", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{resolved_color});
        builder.read(loom::ResourceHandle{resolved_depth});
        builder.writeSwapchain();
    });

    ASSERT_TRUE(graph.compile());
    graph.execute(command_buffer, loom::FrameParams{}, {});
    ASSERT_GE(backend.pass_begins.size(), 1u);
    EXPECT_TRUE(backend.pass_begins[0].has_depth_resolve);
    EXPECT_EQ(backend.pass_begins[0].depth_resolve_target,
              resolved_depth.get());
    EXPECT_EQ(backend.pass_begins[0].depth_resolve_mode,
              loom::DepthResolveMode::Min);
}

TEST(RenderGraph, RejectsDepthResolveFromColorSource) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);

    graph.addPass("bad", [](loom::PassBuilder& builder) {
        const loom::TextureHandle color = builder.createTexture(
            "color",
            loom::TextureDesc{.width = 64, .height = 64, .sample_count = 4});
        const loom::TextureHandle target = builder.createDepth(
            "target", loom::DepthDesc{.width = 64, .height = 64});
        builder.write(loom::ResourceHandle{color});
        builder.resolveDepth(loom::ResourceHandle{color},
                             loom::ResourceHandle{target});
        builder.writeSwapchain();
    });

    EXPECT_FALSE(graph.compile());
}

TEST(RenderGraph, RejectsDepthResolveToMultisampledTarget) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);

    graph.addPass("bad", [](loom::PassBuilder& builder) {
        const loom::TextureHandle depth = builder.createDepth(
            "depth",
            loom::DepthDesc{.width = 64, .height = 64, .sample_count = 4});
        const loom::TextureHandle target = builder.createDepth(
            "target",
            loom::DepthDesc{.width = 64, .height = 64, .sample_count = 4});
        builder.write(loom::ResourceHandle{depth});
        builder.resolveDepth(loom::ResourceHandle{depth},
                             loom::ResourceHandle{target});
        builder.writeSwapchain();
    });

    EXPECT_FALSE(graph.compile());
}

TEST(RenderGraph, RejectsDepthResolveFormatMismatch) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);

    graph.addPass("bad", [](loom::PassBuilder& builder) {
        const loom::TextureHandle depth = builder.createDepth(
            "depth",
            loom::DepthDesc{.format = loom::DepthFormat::D32,
                            .width = 64,
                            .height = 64,
                            .sample_count = 4});
        const loom::TextureHandle target = builder.createDepth(
            "target",
            loom::DepthDesc{.format = loom::DepthFormat::D24S8,
                            .width = 64,
                            .height = 64});
        builder.write(loom::ResourceHandle{depth});
        builder.resolveDepth(loom::ResourceHandle{depth},
                             loom::ResourceHandle{target});
        builder.writeSwapchain();
    });

    EXPECT_FALSE(graph.compile());
}

TEST(RenderGraph, RejectsResolveWithMismatchedAttachmentSamples) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);

    graph.addPass("bad", [](loom::PassBuilder& builder) {
        const loom::TextureHandle color = builder.createTexture(
            "color",
            loom::TextureDesc{.width = 64, .height = 64, .sample_count = 4});
        const loom::TextureHandle depth = builder.createDepth(
            "depth",
            loom::DepthDesc{.width = 64, .height = 64, .sample_count = 2});
        const loom::TextureHandle target = builder.createTexture(
            "target", loom::TextureDesc{.width = 64, .height = 64});
        builder.write(loom::ResourceHandle{color});
        builder.write(loom::ResourceHandle{depth});
        builder.resolve(loom::ResourceHandle{color},
                        loom::ResourceHandle{target});
        builder.writeSwapchain();
    });

    EXPECT_FALSE(graph.compile());
}

TEST(RenderGraph, ExecuteRequiresCompile) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);
    NullCommandBuffer command_buffer;

    int callbacks = 0;
    graph.addPass("forward", [&callbacks](loom::PassBuilder& builder) {
        builder.writeSwapchain();
        builder.setCallback(
            [&callbacks](loom::CommandBuffer&, const loom::FrameParams&) {
                ++callbacks;
            });
    });

    const loom::FrameParams params;
    graph.execute(command_buffer, params, {});
    EXPECT_EQ(callbacks, 0);
    EXPECT_FALSE(graph.lastError().empty());
}

TEST(RenderGraph, RequireSwapchainChangeInvalidatesCompile) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);
    NullCommandBuffer command_buffer;

    int callbacks = 0;
    graph.addPass("forward", [&callbacks](loom::PassBuilder& builder) {
        builder.writeSwapchain();
        builder.setCallback(
            [&callbacks](loom::CommandBuffer&, const loom::FrameParams&) {
                ++callbacks;
            });
    });

    const loom::FrameParams params;
    ASSERT_TRUE(graph.compile());
    graph.execute(command_buffer, params, {});
    EXPECT_EQ(callbacks, 1);

    graph.setRequireSwapchain(false);
    graph.execute(command_buffer, params, {});
    EXPECT_EQ(callbacks, 1);
}

TEST(RenderGraph, RequiresSingleSwapchainOutput) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);

    graph.addPass("forward", [](loom::PassBuilder& builder) {
        builder.writeSwapchain();
    });
    EXPECT_TRUE(graph.compile());
}

TEST(RenderGraph, RejectsMissingSwapchainOutput) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);

    graph.addPass("no-output", [](loom::PassBuilder&) {});
    EXPECT_FALSE(graph.compile());
    EXPECT_FALSE(graph.lastError().empty());
}

TEST(RenderGraph, RejectsDuplicateSwapchainOutput) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);

    graph.addPass("first-output", [](loom::PassBuilder& builder) {
        builder.writeSwapchain();
    });
    graph.addPass("second-output", [](loom::PassBuilder& builder) {
        builder.writeSwapchain();
    });
    EXPECT_FALSE(graph.compile());
}

TEST(RenderGraph, DetectsDependencyCycle) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);

    loom::TextureHandle first;
    loom::TextureHandle second;
    graph.addPass("cycle-a", [&](loom::PassBuilder& builder) {
        first = builder.createTexture("first", {});
        second = builder.createTexture("second", {});
        builder.write(loom::ResourceHandle{first});
        builder.read(loom::ResourceHandle{second});
    });
    graph.addPass("cycle-b", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{first});
        builder.write(loom::ResourceHandle{second});
        builder.writeSwapchain();
    });

    EXPECT_FALSE(graph.compile());
}

TEST(RenderGraph, ExecutesInDependencyOrder) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);
    NullCommandBuffer command_buffer;

    loom::TextureHandle shared;
    std::vector<int> order;

    graph.addPass("resources", [&](loom::PassBuilder& builder) {
        shared = builder.createTexture("shared", {});
    });
    graph.addPass("consumer", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{shared});
        builder.setCallback(
            [&order](loom::CommandBuffer&, const loom::FrameParams&) {
                order.push_back(1);
            });
    });
    graph.addPass("producer", [&](loom::PassBuilder& builder) {
        builder.write(loom::ResourceHandle{shared});
        builder.writeSwapchain();
        builder.setCallback(
            [&order](loom::CommandBuffer&, const loom::FrameParams&) {
                order.push_back(2);
            });
    });

    ASSERT_TRUE(graph.compile());
    graph.execute(command_buffer, loom::FrameParams{}, {});

    ASSERT_EQ(order.size(), 2u);
    EXPECT_EQ(order[0], 2);
    EXPECT_EQ(order[1], 1);
}

TEST(RenderGraph, StorageWriteOrdersReadersDeclaredBeforeWriter) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);
    NullCommandBuffer command_buffer;

    loom::TextureHandle shared;
    std::vector<int> order;

    graph.addPass("resources", [&](loom::PassBuilder& builder) {
        shared = builder.createTexture("shared", {});
    });
    graph.addPass("reader", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{shared});
        builder.setCallback(
            [&order](loom::CommandBuffer&, const loom::FrameParams&) {
                order.push_back(1);
            });
    });
    graph.addPass("storage-writer", [&](loom::PassBuilder& builder) {
        builder.writeStorage(loom::ResourceHandle{shared});
        builder.writeSwapchain();
        builder.setCallback(
            [&order](loom::CommandBuffer&, const loom::FrameParams&) {
                order.push_back(2);
            });
    });

    ASSERT_TRUE(graph.compile());
    graph.execute(command_buffer, loom::FrameParams{}, {});

    ASSERT_EQ(order.size(), 2u);
    EXPECT_EQ(order[0], 2);
    EXPECT_EQ(order[1], 1);
}

TEST(RenderGraph, AsyncComputeRejectsSameFrameGraphicsDependency) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);
    graph.setRequireSwapchain(false);

    loom::TextureHandle shared;
    graph.addPass("graphics", [&](loom::PassBuilder& builder) {
        shared = builder.createTexture("shared", {});
        builder.write(loom::ResourceHandle{shared});
    });
    graph.addPass("async", [&](loom::PassBuilder& builder) {
        builder.setComputeQueue();
        builder.read(loom::ResourceHandle{shared});
    });

    EXPECT_FALSE(graph.compile());
}

TEST(RenderGraph, AsyncComputeCanFeedGraphics) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);
    graph.setRequireSwapchain(false);

    loom::TextureHandle storage;
    graph.addPass("async", [&](loom::PassBuilder& builder) {
        storage = builder.createTexture("storage", {});
        builder.writeStorage(loom::ResourceHandle{storage});
        builder.setComputeQueue();
    });
    graph.addPass("graphics", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{storage});
    });

    EXPECT_TRUE(graph.compile());
}

TEST(RenderGraph, RepeatedWritesEmitWawBarrier) {
    CountingSubmitPolicy policy;
    RecordingGraphBackend backend;
    auto graph = makeGraph(policy, &backend);
    graph.setRequireSwapchain(false);
    NullCommandBuffer command_buffer;

    loom::BufferHandle buffer;
    graph.addPass("first", [&](loom::PassBuilder& builder) {
        buffer = builder.createBuffer(
            "buffer", loom::BufferDesc{.size_bytes = 64});
        builder.write(loom::ResourceHandle{buffer});
    });
    graph.addPass("second", [&](loom::PassBuilder& builder) {
        builder.write(loom::ResourceHandle{buffer});
    });

    ASSERT_TRUE(graph.compile());
    graph.execute(command_buffer, loom::FrameParams{}, {});

    int waw = 0;
    for (const RecordingGraphBackend::Transition& transition :
         backend.transitions) {
        if (transition.token == buffer.get() &&
            transition.from ==
                loom::detail::GraphResourceUsage::ShaderWrite &&
            transition.to == loom::detail::GraphResourceUsage::ShaderWrite) {
            ++waw;
        }
    }
    EXPECT_EQ(waw, 1);
}

TEST(RenderGraph, ReadWriteAfterWriteUpgradesAccess) {
    CountingSubmitPolicy policy;
    RecordingGraphBackend backend;
    auto graph = makeGraph(policy, &backend);
    graph.setRequireSwapchain(false);
    NullCommandBuffer command_buffer;

    loom::BufferHandle buffer;
    graph.addPass("write", [&](loom::PassBuilder& builder) {
        buffer = builder.createBuffer(
            "buffer", loom::BufferDesc{.size_bytes = 64});
        builder.write(loom::ResourceHandle{buffer});
    });
    graph.addPass("read_write", [&](loom::PassBuilder& builder) {
        builder.readWrite(loom::ResourceHandle{buffer});
    });

    ASSERT_TRUE(graph.compile());
    graph.execute(command_buffer, loom::FrameParams{}, {});

    bool upgraded = false;
    for (const RecordingGraphBackend::Transition& transition :
         backend.transitions) {
        if (transition.token == buffer.get() &&
            transition.to ==
                loom::detail::GraphResourceUsage::ShaderReadWrite) {
            upgraded = true;
        }
    }
    EXPECT_TRUE(upgraded);
}

TEST(RenderGraph, ModifyBetweenFramesTriggersRecompile) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);
    NullCommandBuffer command_buffer;

    int callbacks = 0;
    graph.addPass("forward", [&callbacks](loom::PassBuilder& builder) {
        builder.writeSwapchain();
        builder.setCallback(
            [&callbacks](loom::CommandBuffer&, const loom::FrameParams&) {
                ++callbacks;
            });
    });
    ASSERT_TRUE(graph.compile());

    graph.addPass("extra", [&callbacks](loom::PassBuilder& builder) {
        builder.setCallback(
            [&callbacks](loom::CommandBuffer&, const loom::FrameParams&) {
                ++callbacks;
            });
    });

    graph.execute(command_buffer, loom::FrameParams{}, {});
    EXPECT_EQ(callbacks, 0);

    ASSERT_TRUE(graph.compile());
    graph.execute(command_buffer, loom::FrameParams{}, {});
    EXPECT_EQ(callbacks, 2);
}

TEST(RenderGraph, SubmitItemsUsesSubmitPolicy) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);
    NullCommandBuffer command_buffer;

    graph.addPass("forward", [](loom::PassBuilder& builder) {
        builder.writeSwapchain();
        builder.submitItems();
    });
    ASSERT_TRUE(graph.compile());

    std::vector<loom::RenderItem> items(3);
    graph.execute(command_buffer, loom::FrameParams{}, items);

    EXPECT_EQ(policy.calls, 1);
    EXPECT_EQ(policy.items, 3u);
    EXPECT_FALSE(policy.last_override);
}

TEST(RenderGraph, RejectsUndeclaredResource) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);

    graph.addPass("forward", [](loom::PassBuilder& builder) {
        builder.read(loom::TextureHandle{});
        builder.writeSwapchain();
    });

    EXPECT_FALSE(graph.compile());
}

TEST(RenderGraph, PassCameraOverridesFrameParams) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);
    NullCommandBuffer command_buffer;

    loom::Camera camera;
    camera.setPerspective(60.0f, 1.5f, 0.1f, 100.0f);
    camera.lookAt(glm::vec3(3.0f, 4.0f, 5.0f), glm::vec3(0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));

    glm::mat4 seen_view{1.0f};
    glm::mat4 seen_projection{1.0f};
    glm::vec3 seen_position{0.0f};

    graph.addPass("camera", [&](loom::PassBuilder& builder) {
        builder.setCamera(camera);
        builder.writeSwapchain();
        builder.setCallback([&](loom::CommandBuffer&,
                                const loom::FrameParams& params) {
            seen_view = params.view_matrix;
            seen_projection = params.projection_matrix;
            seen_position = params.camera_position;
        });
    });

    ASSERT_TRUE(graph.compile());
    graph.execute(command_buffer, loom::FrameParams{}, {});

    EXPECT_TRUE(seen_view == camera.view());
    EXPECT_TRUE(seen_projection == camera.projection());
    EXPECT_EQ(seen_position, camera.position());
}

TEST(RenderGraph, SubmitItemsPassesOverrideMaterial) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);
    NullCommandBuffer command_buffer;

    loom::MaterialDesc desc;
    desc.vertex_shader = "basic.vert.spv";
    desc.fragment_shader = "basic.frag.spv";
    auto material_result = loom::detail::ResourceFactory::makeMaterial(desc);
    ASSERT_TRUE(material_result);
    auto material = std::shared_ptr<loom::Material>(std::move(*material_result));
    loom::SharedResource<loom::Material> material_resource(material);
    const loom::MaterialHandle override_material = material_resource;

    graph.addPass("forward", [&](loom::PassBuilder& builder) {
        builder.writeSwapchain();
        builder.submitItems(override_material);
    });
    ASSERT_TRUE(graph.compile());

    graph.execute(command_buffer, loom::FrameParams{}, {});

    EXPECT_EQ(policy.calls, 1);
    EXPECT_EQ(policy.last_override.get(), material.get());
}

TEST(RenderGraph, ExportContainsSwapchainSink) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);

    graph.addPass("forward", [](loom::PassBuilder& builder) {
        builder.writeSwapchain();
    });
    ASSERT_TRUE(graph.compile());

    const std::string dot = graph.exportDot();
    const std::string json = graph.exportJson();

    EXPECT_NE(dot.find("swapchain"), std::string::npos);
    EXPECT_NE(dot.find("present"), std::string::npos);
    EXPECT_NE(json.find("\"swapchain_pass\""), std::string::npos);
    EXPECT_NE(json.find("\"present\": true"), std::string::npos);
}

TEST(RenderGraph, CompileCreatesBackendResourcesAndPlansBarriers) {
    CountingSubmitPolicy policy;
    RecordingGraphBackend backend;
    auto graph = makeGraph(policy, &backend);
    NullCommandBuffer command_buffer;

    loom::TextureHandle color;
    graph.addPass("producer", [&](loom::PassBuilder& builder) {
        color = builder.createTexture("color", loom::TextureDesc{});
        builder.write(loom::ResourceHandle{color});
    });
    graph.addPass("consumer", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{color});
        builder.writeSwapchain();
    });

    ASSERT_TRUE(graph.compile());
    EXPECT_EQ(backend.textures_created, 1);

    const std::string json = graph.exportJson();
    EXPECT_NE(json.find("color_attachment"), std::string::npos);
    EXPECT_NE(json.find("sampled"), std::string::npos);

    const std::string dot = graph.exportDot();
    EXPECT_NE(dot.find("color_attachment->sampled"), std::string::npos);

    graph.execute(command_buffer, loom::FrameParams{}, {});

    ASSERT_EQ(backend.transitions.size(), 2u);
    EXPECT_EQ(backend.transitions[0].token, color.get());
    EXPECT_TRUE(backend.transitions[0].from ==
                loom::detail::GraphResourceUsage::Undefined);
    EXPECT_TRUE(backend.transitions[0].to ==
                loom::detail::GraphResourceUsage::ColorAttachment);
    EXPECT_TRUE(backend.transitions[1].from ==
                loom::detail::GraphResourceUsage::ColorAttachment);
    EXPECT_TRUE(backend.transitions[1].to ==
                loom::detail::GraphResourceUsage::Sampled);

    graph.clear();
    EXPECT_EQ(backend.textures_destroyed, 1);
}

TEST(RenderGraph, DepthAndBufferBarriersArePlanned) {
    CountingSubmitPolicy policy;
    RecordingGraphBackend backend;
    auto graph = makeGraph(policy, &backend);

    loom::TextureHandle depth;
    loom::BufferHandle buffer;
    graph.addPass("forward", [&](loom::PassBuilder& builder) {
        depth = builder.createDepth("depth", loom::DepthDesc{});
        buffer = builder.createBuffer(
            "indices", loom::BufferDesc{.size_bytes = 256});
        builder.write(loom::ResourceHandle{depth});
        builder.read(loom::ResourceHandle{buffer});
        builder.writeSwapchain();
    });

    ASSERT_TRUE(graph.compile());
    EXPECT_EQ(backend.textures_created, 1);
    EXPECT_EQ(backend.buffers_created, 1);

    const std::string json = graph.exportJson();
    EXPECT_NE(json.find("depth_attachment"), std::string::npos);
    EXPECT_NE(json.find("shader_read"), std::string::npos);
}

TEST(RenderGraph, PlansBarriersFromBackendLastUsage) {
    CountingSubmitPolicy policy;
    RecordingGraphBackend backend;
    auto graph = makeGraph(policy, &backend);
    NullCommandBuffer command_buffer;

    loom::TextureHandle color;
    graph.addPass("sample", [&](loom::PassBuilder& builder) {
        color = builder.createTexture("color", loom::TextureDesc{});
        builder.read(loom::ResourceHandle{color});
        builder.writeSwapchain();
    });
    ASSERT_TRUE(color);

    backend.last_usages[color.get()] =
        loom::detail::GraphResourceUsage::ColorAttachment;
    ASSERT_TRUE(graph.compile());

    const std::string json = graph.exportJson();
    EXPECT_NE(json.find("\"from\": \"color_attachment\""),
              std::string::npos);
    EXPECT_NE(json.find("\"to\": \"sampled\""), std::string::npos);

    graph.execute(command_buffer, loom::FrameParams{}, {});

    ASSERT_EQ(backend.transitions.size(), 1u);
    EXPECT_EQ(backend.transitions[0].from,
              loom::detail::GraphResourceUsage::ColorAttachment);
    EXPECT_EQ(backend.transitions[0].to,
              loom::detail::GraphResourceUsage::Sampled);
}

TEST(RenderGraph, ClearInvalidatesGraph) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);

    graph.addPass("forward", [](loom::PassBuilder& builder) {
        builder.writeSwapchain();
    });
    ASSERT_TRUE(graph.compile());

    graph.clear();
    EXPECT_FALSE(graph.compile());
}

TEST(RenderGraph, ForwardsIndirectDrawToSubmitPolicy) {
    CountingSubmitPolicy policy;
    auto graph = makeGraph(policy);
    NullCommandBuffer command_buffer;

    graph.addPass("forward", [](loom::PassBuilder& builder) {
        builder.writeSwapchain();
        builder.submitItems();
    });
    ASSERT_TRUE(graph.compile());

    loom::Buffer commands("gpu.commands");
    loom::BorrowedResource<loom::Buffer> borrowed(&commands);
    loom::BufferHandle handle(borrowed);
    graph.setIndirectDraw(handle, 20, true);

    graph.execute(command_buffer, loom::FrameParams{}, {});

    EXPECT_EQ(policy.calls, 1);
    EXPECT_TRUE(policy.gpu_culled);
    EXPECT_EQ(policy.indirect_stride, 20u);
    EXPECT_EQ(policy.indirect_commands.get(), &commands);
}

TEST(RenderGraph, ForwardsLoadOpsToBackend) {
    CountingSubmitPolicy policy;
    RecordingGraphBackend backend;
    auto graph = makeGraph(policy, &backend);
    NullCommandBuffer command_buffer;

    graph.addPass("forward", [](loom::PassBuilder& builder) {
        builder.createDepth("depth", loom::DepthDesc{});
        builder.writeSwapchain();
        builder.setLoadOp(loom::LoadOp::Load, loom::LoadOp::Load);
    });
    ASSERT_TRUE(graph.compile());

    graph.execute(command_buffer, loom::FrameParams{}, {});

    ASSERT_EQ(backend.pass_begins.size(), 1u);
    EXPECT_EQ(backend.pass_begins[0].color_load_op, loom::LoadOp::Load);
    EXPECT_EQ(backend.pass_begins[0].depth_load_op, loom::LoadOp::Load);
}

TEST(RenderGraph, ForwardsSubpassColorsAndLoadOps) {
    CountingSubmitPolicy policy;
    RecordingGraphBackend backend;
    auto graph = makeGraph(policy, &backend);
    graph.setRequireSwapchain(false);
    NullCommandBuffer command_buffer;

    loom::TextureHandle gbuffer_a;
    loom::TextureHandle gbuffer_b;
    loom::TextureHandle gbuffer_c;
    loom::TextureHandle depth;
    graph.addPass("gbuffer", [&](loom::PassBuilder& builder) {
        gbuffer_a = builder.createTexture("a", loom::TextureDesc{});
        gbuffer_b = builder.createTexture("b", loom::TextureDesc{});
        gbuffer_c = builder.createTexture("c", loom::TextureDesc{});
        depth = builder.createDepth("depth", loom::DepthDesc{});
        builder.write(loom::ResourceHandle{depth});

        std::vector<loom::SubpassDesc> subpasses(2);
        subpasses[0].colors = {gbuffer_a, gbuffer_b};
        subpasses[0].color_load_op = loom::LoadOp::Load;
        subpasses[0].depth_load_op = loom::LoadOp::Load;
        subpasses[1].colors = {gbuffer_c};
        subpasses[1].color_load_op = loom::LoadOp::Load;
        subpasses[1].depth_load_op = loom::LoadOp::Load;
        builder.setSubpasses(std::move(subpasses));
    });
    ASSERT_TRUE(graph.compile());

    graph.execute(command_buffer, loom::FrameParams{}, {});

    ASSERT_EQ(backend.multi_pass_begins.size(), 1u);
    const auto& begin = backend.multi_pass_begins[0];
    EXPECT_EQ(begin.depth, depth.get());
    ASSERT_EQ(begin.subpasses.size(), 2u);
    ASSERT_EQ(begin.subpasses[0].colors.size(), 2u);
    EXPECT_EQ(begin.subpasses[0].colors[0], gbuffer_a.get());
    EXPECT_EQ(begin.subpasses[0].colors[1], gbuffer_b.get());
    EXPECT_EQ(begin.subpasses[0].color_load_op, loom::LoadOp::Load);
    EXPECT_EQ(begin.subpasses[0].depth_load_op, loom::LoadOp::Load);
    ASSERT_EQ(begin.subpasses[1].colors.size(), 1u);
    EXPECT_EQ(begin.subpasses[1].colors[0], gbuffer_c.get());
}

TEST(RenderGraph, ImportsExternalTextureAndBuffer) {
    CountingSubmitPolicy policy;
    RecordingGraphBackend backend;
    auto graph = makeGraph(policy, &backend);
    graph.setRequireSwapchain(true);
    NullCommandBuffer command_buffer;

    loom::Texture external_texture("external");
    external_texture.setNativeView(reinterpret_cast<void*>(0x1));
    external_texture.setNativeImage(reinterpret_cast<void*>(0x2));
    external_texture.setDesc(loom::TextureDesc{
        .format = loom::TextureFormat::RGBA8_UNORM, .width = 4, .height = 4});
    loom::BorrowedResource<loom::Texture> borrowed_texture(&external_texture);
    loom::TextureHandle texture_handle = borrowed_texture;

    loom::Buffer external_buffer("external", reinterpret_cast<void*>(0x3));
    external_buffer.setSizeBytes(64);
    loom::BorrowedResource<loom::Buffer> borrowed_buffer(&external_buffer);
    loom::BufferHandle buffer_handle = borrowed_buffer;

    graph.addPass("forward", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle imported =
            builder.importTexture("external", texture_handle);
        const loom::BufferHandle imported_buffer =
            builder.importBuffer("external_buffer", buffer_handle);
        EXPECT_TRUE(imported);
        EXPECT_TRUE(imported_buffer);
        builder.read(loom::ResourceHandle{imported});
        builder.read(loom::ResourceHandle{imported_buffer});
        builder.writeSwapchain();
    });

    ASSERT_TRUE(graph.compile()) << graph.lastError();
    graph.execute(command_buffer, loom::FrameParams{}, {});

    EXPECT_EQ(backend.imported_textures, 1);
    EXPECT_EQ(backend.imported_buffers, 1);
}

TEST(RenderGraph, SinglePassForwardsAllColors) {
    CountingSubmitPolicy policy;
    RecordingGraphBackend backend;
    auto graph = makeGraph(policy, &backend);
    graph.setRequireSwapchain(false);
    NullCommandBuffer command_buffer;

    loom::TextureHandle first;
    loom::TextureHandle second;
    graph.addPass("mrt", [&](loom::PassBuilder& builder) {
        first = builder.createTexture("first", loom::TextureDesc{});
        second = builder.createTexture("second", loom::TextureDesc{});
        builder.write(loom::ResourceHandle{first});
        builder.write(loom::ResourceHandle{second});
    });

    ASSERT_TRUE(graph.compile()) << graph.lastError();
    graph.execute(command_buffer, loom::FrameParams{}, {});

    ASSERT_EQ(backend.multi_pass_begins.size(), 1u);
    ASSERT_EQ(backend.multi_pass_begins[0].subpasses.size(), 1u);
    const auto& colors = backend.multi_pass_begins[0].subpasses[0].colors;
    ASSERT_EQ(colors.size(), 2u);
    EXPECT_EQ(colors[0], first.get());
    EXPECT_EQ(colors[1], second.get());
}

TEST(RenderGraph, WriteSwapchainKeepsExplicitColor) {
    CountingSubmitPolicy policy;
    RecordingGraphBackend backend;
    auto graph = makeGraph(policy, &backend);
    NullCommandBuffer command_buffer;

    loom::TextureHandle color;
    graph.addPass("forward", [&](loom::PassBuilder& builder) {
        color = builder.createTexture("color", loom::TextureDesc{});
        builder.write(loom::ResourceHandle{color});
        builder.writeSwapchain();
    });

    ASSERT_TRUE(graph.compile()) << graph.lastError();
    graph.execute(command_buffer, loom::FrameParams{}, {});

    ASSERT_EQ(backend.multi_pass_begins.size(), 1u);
    ASSERT_EQ(backend.multi_pass_begins[0].subpasses.size(), 1u);
    const auto& subpass = backend.multi_pass_begins[0].subpasses[0];
    EXPECT_TRUE(subpass.swapchain);
    ASSERT_EQ(subpass.colors.size(), 1u);
    EXPECT_EQ(subpass.colors[0], color.get());
}

TEST(RenderGraph, SubpassesRunPassCallbackAndSubmitItems) {
    CountingSubmitPolicy policy;
    RecordingGraphBackend backend;
    auto graph = makeGraph(policy, &backend);
    graph.setRequireSwapchain(false);
    NullCommandBuffer command_buffer;

    int subpass_calls = 0;
    int pass_calls = 0;
    graph.addPass("subpass", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle color =
            builder.createTexture("color", loom::TextureDesc{});
        std::vector<loom::SubpassDesc> subpasses(1);
        subpasses[0].color = color;
        subpasses[0].callback = [&](loom::CommandBuffer&,
                                    const loom::FrameParams&) {
            ++subpass_calls;
        };
        builder.setSubpasses(std::move(subpasses));
        builder.setCallback([&](loom::CommandBuffer&,
                                const loom::FrameParams&) {
            ++pass_calls;
        });
        builder.submitItems();
    });

    ASSERT_TRUE(graph.compile()) << graph.lastError();
    std::vector<loom::RenderItem> items(2);
    graph.execute(command_buffer, loom::FrameParams{}, items);

    EXPECT_EQ(subpass_calls, 1);
    EXPECT_EQ(pass_calls, 1);
    EXPECT_EQ(policy.calls, 1);
    EXPECT_EQ(policy.items, 2u);
}

TEST(RenderGraph, PassLevelWriteSwapchainReachesSubpass) {
    CountingSubmitPolicy policy;
    RecordingGraphBackend backend;
    auto graph = makeGraph(policy, &backend);
    NullCommandBuffer command_buffer;

    graph.addPass("subpass", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle color =
            builder.createTexture("color", loom::TextureDesc{});
        std::vector<loom::SubpassDesc> subpasses(1);
        subpasses[0].color = color;
        builder.setSubpasses(std::move(subpasses));
        builder.writeSwapchain();
    });

    ASSERT_TRUE(graph.compile()) << graph.lastError();
    graph.execute(command_buffer, loom::FrameParams{}, {});

    ASSERT_EQ(backend.multi_pass_begins.size(), 1u);
    ASSERT_EQ(backend.multi_pass_begins[0].subpasses.size(), 1u);
    EXPECT_TRUE(backend.multi_pass_begins[0].subpasses[0].swapchain);
}
