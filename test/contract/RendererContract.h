#pragma once

#include <gtest/gtest.h>

#include <loom/Camera.h>
#include <loom/Loom.h>
#include <loom/builtin/Meshes.h>
#include <loom/internal/Buffer.h>
#include <loom/internal/GpuDriven.h>
#include <loom/internal/RendererDiagnostics.h>
#include <loom/internal/ResourceFactory.h>
#include <loom/internal/Texture.h>
#include <loom/policy/PresentPolicy.h>
#include <loom/policy/SubmitPolicy.h>

#include <vulkan/vulkan.h>

#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

namespace {

inline loom::ComputeCommands& computeOf(loom::CommandBuffer& command_buffer) {
    return *command_buffer.computeCommands();
}

inline loom::QueryCommands& queriesOf(loom::CommandBuffer& command_buffer) {
    return *command_buffer.queryCommands();
}

inline loom::SecondaryCommands& secondaryOf(
    loom::CommandBuffer& command_buffer) {
    return *command_buffer.secondaryCommands();
}


loom::Window requireWindow(loom::WindowDesc desc) {
    auto result = loom::Window::create(std::move(desc));
    if (!result) {
        std::fprintf(stderr, "Window::create failed: %s\n",
                     result.error().message.c_str());
        std::exit(1);
    }
    return std::move(*result);
}

loom::Expected<loom::Renderer, loom::Error> tryRenderer(
    loom::Window& window, loom::Profile profile) {
    return loom::Renderer::create(window, std::move(profile));
}

std::string testShader(const char* name) {
    return std::string(LOOM_TEST_SHADER_DIR) + "/" + name;
}

class ScopedEnvVar {
public:
    ScopedEnvVar(const char* name, const char* value) : name_(name) {
#ifdef _WIN32
        size_t length = 0;
        _dupenv_s(&old_value_, &length, name);
        _putenv_s(name, value);
#else
        const char* existing = std::getenv(name);
        if (existing != nullptr) {
            old_value_ = ::strdup(existing);
        }
        setenv(name, value, 1);
#endif
    }

    ~ScopedEnvVar() {
#ifdef _WIN32
        _putenv_s(name_.c_str(), old_value_ == nullptr ? "" : old_value_);
        free(old_value_);
#else
        if (old_value_ != nullptr) {
            setenv(name_.c_str(), old_value_, 1);
            free(old_value_);
        } else {
            unsetenv(name_.c_str());
        }
#endif
    }

    ScopedEnvVar(const ScopedEnvVar&) = delete;
    ScopedEnvVar& operator=(const ScopedEnvVar&) = delete;

private:
    std::string name_;
    char*       old_value_ = nullptr;
};

class CountingRendererSubmitPolicy final : public loom::SubmitPolicy {
public:
    const char* name() const noexcept override {
        return "CountingRendererSubmitPolicy";
    }

    void submit(const loom::SubmitContext& context) override {
        ++calls;
        items += context.items.size();
    }

    int    calls = 0;
    size_t items = 0;
};

class CountingFifoPresentPolicy final : public loom::PresentPolicy {
public:
    const char* name() const noexcept override {
        return "CountingFifoPresentPolicy";
    }

    loom::PresentMode preferredMode() const noexcept override {
        return loom::PresentMode::Fifo;
    }

    loom::PresentMode resolveMode(
        std::span<const loom::PresentMode> supported) const noexcept override {
        ++resolve_calls;
        for (loom::PresentMode mode : supported) {
            if (mode == loom::PresentMode::Fifo) {
                return mode;
            }
        }
        return loom::PresentMode::Fifo;
    }

    uint32_t frameRateLimit() const noexcept override { return 0; }

    mutable int resolve_calls = 0;
};

}  // namespace

TEST(Renderer, RejectsEmptyProfile) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer empty profile",
        .width = 640,
        .height = 480,
        .resizable = true,
    });

    auto result = loom::Renderer::create(window, loom::Profile{});
    ASSERT_TRUE(!result);
    ASSERT_TRUE(result.error().code ==
                loom::Error::Code::InvalidPolicyCombination);
}

TEST(Renderer, DefaultCameraProvidesFrameParams) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer default camera",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    const loom::FrameContext context = renderer.beginFrame();
    const loom::FrameParams& params = context.frameParams();
    EXPECT_FALSE(params.view_matrix == glm::mat4(1.0f));
    EXPECT_FALSE(params.projection_matrix == glm::mat4(1.0f));
    EXPECT_TRUE(params.camera_position == glm::vec3(0.0f, 0.0f, 3.0f));
    renderer.endFrame();
}

TEST(Renderer, SimpleProfileRunsFrames) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer simple",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
    });
    ASSERT_TRUE(material);

    for (uint32_t frame = 1; frame <= 3; ++frame) {
        loom::FrameContext context = renderer.beginFrame();
        ASSERT_TRUE(context.frameIndex() == frame);
        ASSERT_TRUE(context.timelineValue() == frame);

        renderer.draw(mesh->view(), material->view());
        renderer.endFrame();
    }
}

TEST(Renderer, FenceArrayProfileRunsFrames) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer fence array",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Compatible());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
    });
    ASSERT_TRUE(material);

    for (uint32_t frame = 1; frame <= 4; ++frame) {
        loom::FrameContext context = renderer.beginFrame();
        ASSERT_TRUE(context.frameIndex() == frame);
        ASSERT_TRUE(context.timelineValue() == frame);
        renderer.draw(mesh->view(), material->view());
        renderer.endFrame();
    }
}

TEST(Renderer, SwitchSyncPolicyTimelineToFenceArray) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer switch sync",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
    });
    ASSERT_TRUE(material);

    for (uint32_t frame = 1; frame <= 2; ++frame) {
        loom::FrameContext context = renderer.beginFrame();
        ASSERT_TRUE(context.frameIndex() == frame);
        renderer.draw(mesh->view(), material->view());
        renderer.endFrame();
    }

    auto replaced = renderer.setSyncPolicy(loom::createFenceArraySyncPolicy());
    ASSERT_TRUE(replaced);

    for (uint32_t frame = 3; frame <= 4; ++frame) {
        loom::FrameContext context = renderer.beginFrame();
        ASSERT_TRUE(context.frameIndex() == frame);
        renderer.draw(mesh->view(), material->view());
        renderer.endFrame();
    }
}

TEST(Renderer, DepthMaterialRunsFrames) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer depth material",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .requires_depth = true,
        .depth_test = true,
        .depth_write = true,
    });
    ASSERT_TRUE(material);

    const std::string graph_json = renderer.graph().exportJson();
    EXPECT_NE(graph_json.find("depth"), std::string::npos);

    for (uint32_t frame = 1; frame <= 3; ++frame) {
        loom::FrameContext context = renderer.beginFrame();
        ASSERT_TRUE(context.frameIndex() == frame);
        renderer.draw(mesh->view(), material->view());
        renderer.endFrame();
    }
}

TEST(Renderer, GraphTextureFeedsMaterialDescriptor) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer graph texture",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);

    loom::TextureHandle source;
    renderer.graph().clear();
    renderer.graph().addPass("source", [&](loom::PassBuilder& builder) {
        source = builder.createTexture(
            "source", loom::TextureDesc{.width = 64, .height = 64});
        builder.write(loom::ResourceHandle{source});
    });
    renderer.graph().addPass("forward", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{source});
        builder.writeSwapchain();
        builder.submitItems();
    });

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .image_views = {{0}},
    });
    ASSERT_TRUE(material);

    auto bound = material->get()->setTexture(0, source);
    ASSERT_TRUE(bound);

    for (uint32_t frame = 1; frame <= 2; ++frame) {
        loom::FrameContext context = renderer.beginFrame();
        ASSERT_TRUE(context.frameIndex() == frame);
        renderer.draw(mesh->view(), material->view());
        renderer.endFrame();
    }
}

TEST(Renderer, CustomDepthFormatRunsFrames) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer custom depth format",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .requires_depth = true,
    });
    ASSERT_TRUE(material);

    renderer.graph().clear();
    loom::TextureHandle depth;
    renderer.graph().addPass("forward", [&](loom::PassBuilder& builder) {
        depth = builder.createDepth(
            "depth", loom::DepthDesc{.format = loom::DepthFormat::D24S8});
        builder.write(loom::ResourceHandle{depth});
        builder.writeSwapchain();
        builder.submitItems();
    });

    for (uint32_t frame = 1; frame <= 2; ++frame) {
        loom::FrameContext context = renderer.beginFrame();
        ASSERT_TRUE(context.frameIndex() == frame);
        renderer.draw(mesh->view(), material->view());
        renderer.endFrame();
    }
}

TEST(Renderer, ReportsGpuFrameTimeWhenSupported) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer gpu timing",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
    });
    ASSERT_TRUE(material);

    for (int frame = 0; frame < 5; ++frame) {
        renderer.beginFrame();
        renderer.draw(mesh->view(), material->view());
        renderer.endFrame();
    }

    const float gpu_time = renderer.gpuFrameTimeSeconds();
    if (gpu_time <= 0.0f) {
        GTEST_SKIP() << "GPU timestamps are not supported";
    }
    EXPECT_GT(gpu_time, 0.0f);
}

TEST(Renderer, CreateTextureUploadsPixels) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer texture upload",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    std::vector<std::uint8_t> pixels(4u * 4u * 4u, 0x7Fu);
    auto texture = renderer.createTexture(
        loom::TextureDesc{
            .format = loom::TextureFormat::RGBA8_SRGB,
            .width = 4,
            .height = 4,
        },
        std::span<const std::byte>(
            reinterpret_cast<const std::byte*>(pixels.data()),
            pixels.size()));
    ASSERT_TRUE(texture);
    EXPECT_TRUE(texture->get()->nativeView() != nullptr);

    auto short_data = renderer.createTexture(
        loom::TextureDesc{
            .format = loom::TextureFormat::RGBA8_SRGB,
            .width = 4,
            .height = 4,
        },
        std::span<const std::byte>(
            reinterpret_cast<const std::byte*>(pixels.data()), 4));
    ASSERT_FALSE(short_data);
    EXPECT_EQ(short_data.error().code,
              loom::Error::Code::InvalidAllocationRequest);

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .image_views = {{0}},
    });
    ASSERT_TRUE(material);
    ASSERT_TRUE(material->get()->setTexture(0, texture->view()));

    renderer.beginFrame();
    renderer.draw(mesh->view(), material->view());
    renderer.endFrame();
}

TEST(Renderer, ReportsDeviceCapabilities) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer capabilities",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    const loom::DeviceCapabilities& capabilities = renderer.capabilities();
    EXPECT_GE(capabilities.max_viewports, 1u);
    EXPECT_GE(capabilities.max_color_attachments, 1u);
    EXPECT_GT(capabilities.max_sampler_anisotropy, 0.0f);
    EXPECT_GT(capabilities.max_line_width, 0.0f);
    EXPECT_TRUE(capabilities.compute || !capabilities.multi_draw_indirect);
    EXPECT_GE(renderer.gpuFrameTimeSeconds(), 0.0f);
}

TEST(Renderer, OcclusionQueryReadback) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer occlusion query",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto pool = renderer.createQueryPool(loom::QueryPoolDesc{
        .type = loom::QueryType::Occlusion,
        .count = 1,
    });
    ASSERT_TRUE(pool);

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .cull_mode = loom::CullMode::None,
    });
    ASSERT_TRUE(material);

    renderer.graph().clear();
    renderer.graph().addPass("query", [&](loom::PassBuilder& builder) {
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                queriesOf(command_buffer).beginQuery(pool->view(), 0);
                command_buffer.bindVertexBuffer(
                    0, mesh->get()->vertexBuffer());
                command_buffer.bindMaterial(material->view(),
                                            mesh->get()->vertexLayout());
                command_buffer.draw(3);
                queriesOf(command_buffer).endQuery(pool->view());
            });
    });

    loom::FrameContext context = renderer.beginFrame();
    queriesOf(context.commandBuffer()).resetQueryPool(pool->view());
    renderer.endFrame();

    auto values = renderer.readQueryPool(pool->view());
    ASSERT_TRUE(values);
    ASSERT_EQ(values->size(), 1u);
    EXPECT_GT((*values)[0], 0u);
}

TEST(Renderer, CullModeUsesCounterClockwiseWinding) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer cull winding",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    // Counter-clockwise in Vulkan NDC (y points down).
    const glm::vec3 positions[3] = {
        {-0.6f, -0.6f, 0.0f},
        {0.0f, 0.6f, 0.0f},
        {0.6f, -0.6f, 0.0f},
    };
    auto mesh = renderer.createMesh(loom::mesh_data::fromPositions(
        std::span<const glm::vec3>(positions, 3)));
    ASSERT_TRUE(mesh);

    const auto make_material = [&](loom::CullMode cull_mode) {
        return renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = testShader("triangle.vert.spv"),
            .fragment_shader = testShader("triangle.frag.spv"),
            .cull_mode = cull_mode,
        });
    };
    auto back_material = make_material(loom::CullMode::Back);
    auto front_material = make_material(loom::CullMode::Front);
    ASSERT_TRUE(back_material);
    ASSERT_TRUE(front_material);

    const auto render = [&](loom::MaterialHandle material) {
        loom::TextureHandle output;
        renderer.graph().clear();
        renderer.graph().addPass("cull", [&](loom::PassBuilder& builder) {
            output = builder.createTexture(
                "output", loom::TextureDesc{
                              .format = loom::TextureFormat::RGBA8_UNORM,
                              .width = 64,
                              .height = 64,
                          });
            builder.write(loom::ResourceHandle{output});
            builder.setCallback(
                [&](loom::CommandBuffer& command_buffer,
                    const loom::FrameParams&) {
                    command_buffer.bindVertexBuffer(
                        0, mesh->get()->vertexBuffer());
                    command_buffer.bindMaterial(
                        material, mesh->get()->vertexLayout());
                    command_buffer.draw(3);
                });
        });
        renderer.graph().addPass("present", [&](loom::PassBuilder& builder) {
            builder.read(loom::ResourceHandle{output});
            builder.writeSwapchain();
        });

        renderer.beginFrame();
        renderer.endFrame();
        auto pixels = renderer.readTexture(output);
        if (!pixels) {
            return std::vector<std::byte>{};
        }
        return *pixels;
    };

    const auto back_pixels = render(back_material->view());
    const auto front_pixels = render(front_material->view());
    ASSERT_EQ(back_pixels.size(), 64u * 64u * 4u);
    ASSERT_EQ(front_pixels.size(), 64u * 64u * 4u);

    const size_t center = (32u * 64u + 32u) * 4u;
    EXPECT_GT(static_cast<int>(back_pixels[center + 0]), 100);
    EXPECT_LT(static_cast<int>(front_pixels[center + 0]), 60);
}

TEST(Renderer, PipelineStatisticsQueryPoolIsCreatedWhenSupported) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer pipeline stats",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto pool = renderer.createQueryPool(loom::QueryPoolDesc{
        .type = loom::QueryType::PipelineStatistics,
        .count = 2,
    });
    if (!renderer.capabilities().pipeline_statistics_query) {
        EXPECT_FALSE(pool);
        return;
    }
    ASSERT_TRUE(pool);
    EXPECT_EQ(pool->get()->count(), 2u);
    EXPECT_EQ(pool->get()->valuesPerQuery(), 4u);
}

TEST(Renderer, TextureArraysAndMipLevelsUpload) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer texture arrays",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    std::vector<std::byte> pixels(4u * 4u * 4u * 2u, std::byte{0x40});
    for (size_t index = pixels.size() / 2; index < pixels.size(); ++index) {
        pixels[index] = std::byte{0xC0};
    }

    auto texture = renderer.createTexture(
        loom::TextureDesc{
            .format = loom::TextureFormat::RGBA8_UNORM,
            .width = 4,
            .height = 4,
            .mip_levels = 3,
            .array_layers = 2,
        },
        pixels);
    ASSERT_TRUE(texture);
    EXPECT_EQ(texture->get()->desc().array_layers, 2u);
    EXPECT_EQ(texture->get()->desc().mip_levels, 3u);
    EXPECT_TRUE(texture->get()->nativeView() != nullptr);

    const auto& capabilities = renderer.capabilities();
    if (!capabilities.sampler_anisotropy) {
        return;
    }
    loom::SamplerDesc sampler;
    sampler.min_filter = loom::FilterMode::Nearest;
    sampler.mag_filter = loom::FilterMode::Nearest;
    sampler.address_u = loom::AddressMode::ClampToEdge;
    sampler.anisotropy_enable = true;
    sampler.max_anisotropy = 4;

    loom::MaterialDesc desc;
    desc.vertex_shader = testShader("triangle.vert.spv");
    desc.fragment_shader = testShader("triangle.frag.spv");
    desc.image_views.push_back({0, 1, sampler});
    auto material = renderer.createMaterial(std::move(desc));
    ASSERT_TRUE(material);
    ASSERT_TRUE(material->get()->setTexture(0, texture->view()));
}

TEST(Renderer, TextureCopyClearAndReadback) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer texture ops",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    std::vector<std::byte> pixels(4u * 4u * 4u, std::byte{0x22});
    auto texture = renderer.createTexture(
        loom::TextureDesc{
            .format = loom::TextureFormat::RGBA8_UNORM,
            .width = 4,
            .height = 4,
        },
        pixels);
    ASSERT_TRUE(texture);

    auto copy = renderer.copyTexture(texture->view());
    ASSERT_TRUE(copy);
    auto copied = renderer.readTexture(copy->view());
    ASSERT_TRUE(copied);
    ASSERT_EQ(copied->size(), pixels.size());
    EXPECT_EQ(std::memcmp(copied->data(), pixels.data(), pixels.size()), 0);

    ASSERT_TRUE(renderer.clearTexture(copy->view(), glm::vec4(1.0f)));
    auto cleared = renderer.readTexture(copy->view());
    ASSERT_TRUE(cleared);
    ASSERT_EQ(cleared->size(), pixels.size());
    for (size_t index = 0; index < cleared->size(); ++index) {
        EXPECT_EQ(cleared->at(index), std::byte{0xFF});
    }
}

TEST(Renderer, InputAttachmentReadsPreviousPassTexture) {
    ScopedEnvVar force_legacy("LOOM_FORCE_LEGACY_RENDER_PASS", "1");

    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer input attachment",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);
    ASSERT_TRUE(renderer.capabilities().subpass_input);

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("input.frag.spv"),
        .input_attachments = {
            {0, loom::TextureFormat::RGBA8_UNORM}},
        .cull_mode = loom::CullMode::None,
    });
    ASSERT_TRUE(material);

    loom::TextureHandle scene;
    loom::TextureHandle output;
    renderer.graph().clear();
    renderer.graph().addPass("scene", [&](loom::PassBuilder& builder) {
        scene = builder.createTexture(
            "scene", loom::TextureDesc{
                         .format = loom::TextureFormat::RGBA8_UNORM,
                         .width = 64,
                         .height = 64,
                     });
        builder.write(loom::ResourceHandle{scene});
    });
    renderer.graph().addPass("composite", [&](loom::PassBuilder& builder) {
        output = builder.createTexture(
            "output", loom::TextureDesc{
                          .format = loom::TextureFormat::RGBA8_UNORM,
                          .width = 64,
                          .height = 64,
                      });
        builder.inputAttachment(loom::ResourceHandle{scene});
        builder.write(loom::ResourceHandle{output});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                command_buffer.bindVertexBuffer(
                    0, mesh->get()->vertexBuffer());
                command_buffer.bindMaterial(material->view(),
                                            mesh->get()->vertexLayout());
                command_buffer.draw(3);
            });
    });
    renderer.graph().addPass("present", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{output});
        builder.writeSwapchain();
    });

    ASSERT_TRUE(scene);
    ASSERT_TRUE(output);
    ASSERT_TRUE(material->get()->setInputAttachment(0, scene));

    renderer.beginFrame();
    renderer.endFrame();

    auto pixels = renderer.readTexture(output);
    ASSERT_TRUE(pixels);
    ASSERT_EQ(pixels->size(), 64u * 64u * 4u);
    const size_t center = (32u * 64u + 32u) * 4u;
    EXPECT_GT(static_cast<int>((*pixels)[center + 2]),
              static_cast<int>((*pixels)[center + 0]));
    EXPECT_GT(static_cast<int>((*pixels)[center + 0]), 5);
}

TEST(Renderer, MultiSubpassReadsPreviousSubpassOutput) {
    ScopedEnvVar force_legacy("LOOM_FORCE_LEGACY_RENDER_PASS", "1");

    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer multi subpass",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);
    ASSERT_TRUE(renderer.capabilities().subpass_input);

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("input.frag.spv"),
        .input_attachments = {
            {0, loom::TextureFormat::RGBA8_UNORM}},
        .cull_mode = loom::CullMode::None,
    });
    ASSERT_TRUE(material);

    loom::TextureHandle first_color;
    loom::TextureHandle second_color;
    loom::TextureHandle depth;
    renderer.graph().clear();
    renderer.graph().addPass("multi", [&](loom::PassBuilder& builder) {
        first_color = builder.createTexture(
            "first", loom::TextureDesc{
                         .format = loom::TextureFormat::RGBA8_UNORM,
                         .width = 64,
                         .height = 64,
                     });
        second_color = builder.createTexture(
            "second", loom::TextureDesc{
                          .format = loom::TextureFormat::RGBA8_UNORM,
                          .width = 64,
                          .height = 64,
                      });
        depth = builder.createDepth("depth", loom::DepthDesc{
                                                  .width = 64,
                                                  .height = 64,
                                              });
        builder.write(loom::ResourceHandle{depth});

        std::vector<loom::SubpassDesc> subpasses(2);
        subpasses[0].color = first_color;
        subpasses[1].color = second_color;
        subpasses[1].inputs = {first_color};
        subpasses[1].callback =
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                command_buffer.bindVertexBuffer(
                    0, mesh->get()->vertexBuffer());
                command_buffer.bindMaterial(material->view(),
                                            mesh->get()->vertexLayout());
                command_buffer.draw(3);
            };
        builder.setSubpasses(std::move(subpasses));
    });
    renderer.graph().addPass("present", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{second_color});
        builder.writeSwapchain();
    });

    ASSERT_TRUE(first_color);
    ASSERT_TRUE(second_color);
    ASSERT_TRUE(depth);
    ASSERT_TRUE(material->get()->setInputAttachment(0, first_color));

    renderer.beginFrame();
    renderer.endFrame();

    auto pixels = renderer.readTexture(second_color);
    ASSERT_TRUE(pixels);
    ASSERT_EQ(pixels->size(), 64u * 64u * 4u);
    const size_t center = (32u * 64u + 32u) * 4u;
    EXPECT_GT(static_cast<int>((*pixels)[center + 2]),
              static_cast<int>((*pixels)[center + 0]));
    EXPECT_GT(static_cast<int>((*pixels)[center + 0]), 5);
}

TEST(Renderer, MultipleMultiSubpassPassesCoexistInFrame) {
    ScopedEnvVar force_legacy("LOOM_FORCE_LEGACY_RENDER_PASS", "1");

    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer multi subpass signatures",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);
    if (!renderer.capabilities().subpass_input) {
        GTEST_SKIP() << "legacy subpass input is not available";
    }

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .cull_mode = loom::CullMode::None,
    });
    ASSERT_TRUE(material);

    const auto draw = [&](loom::CommandBuffer& command_buffer,
                          const loom::FrameParams&) {
        command_buffer.bindVertexBuffer(0, mesh->get()->vertexBuffer());
        command_buffer.bindMaterial(material->view(),
                                    mesh->get()->vertexLayout());
        command_buffer.draw(3);
    };

    loom::TextureHandle first_output;
    loom::TextureHandle second_output;
    renderer.graph().clear();
    renderer.graph().addPass("multi_unorm", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle color_a = builder.createTexture(
            "unorm_a", loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                                         .width = 64,
                                         .height = 64});
        const loom::TextureHandle color_b = builder.createTexture(
            "unorm_b", loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                                         .width = 64,
                                         .height = 64});
        const loom::TextureHandle depth = builder.createDepth(
            "unorm_depth",
            loom::DepthDesc{.format = loom::DepthFormat::D32,
                            .width = 64,
                            .height = 64});
        builder.write(loom::ResourceHandle{depth});
        std::vector<loom::SubpassDesc> subpasses(2);
        subpasses[0].color = color_a;
        subpasses[0].callback = draw;
        subpasses[1].color = color_b;
        subpasses[1].callback = draw;
        builder.setSubpasses(std::move(subpasses));
        second_output = color_b;
    });
    renderer.graph().addPass("multi_srgb", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle color_a = builder.createTexture(
            "srgb_a", loom::TextureDesc{.format = loom::TextureFormat::RGBA8_SRGB,
                                        .width = 64,
                                        .height = 64});
        const loom::TextureHandle color_b = builder.createTexture(
            "srgb_b", loom::TextureDesc{.format = loom::TextureFormat::RGBA8_SRGB,
                                        .width = 64,
                                        .height = 64});
        const loom::TextureHandle depth = builder.createDepth(
            "srgb_depth",
            loom::DepthDesc{.format = loom::DepthFormat::D24S8,
                            .width = 64,
                            .height = 64});
        builder.write(loom::ResourceHandle{depth});
        std::vector<loom::SubpassDesc> subpasses(2);
        subpasses[0].color = color_a;
        subpasses[0].callback = draw;
        subpasses[1].color = color_b;
        subpasses[1].callback = draw;
        builder.setSubpasses(std::move(subpasses));
        first_output = color_b;
    });
    renderer.graph().addPass("present", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{first_output});
        builder.read(loom::ResourceHandle{second_output});
        builder.writeSwapchain();
    });

    renderer.beginFrame();
    renderer.endFrame();
    loom::detail::rendererWaitIdle(renderer);

    const auto check_center = [](std::span<const std::byte> pixels) {
        const std::size_t center = (32u * 64u + 32u) * 4u;
        if (center + 2 >= pixels.size()) {
            return false;
        }
        const int red = std::to_integer<int>(pixels[center]);
        const int green = std::to_integer<int>(pixels[center + 1]);
        const int blue = std::to_integer<int>(pixels[center + 2]);
        return red > 10 && red > green && green > blue;
    };

    auto unorm_pixels = renderer.readTexture(second_output);
    auto srgb_pixels = renderer.readTexture(first_output);
    ASSERT_TRUE(unorm_pixels);
    ASSERT_TRUE(srgb_pixels);
    EXPECT_TRUE(check_center(*unorm_pixels));
    EXPECT_TRUE(check_center(*srgb_pixels));
}

TEST(Renderer, LoadOpPreservesAttachmentContents) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer load op",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .cull_mode = loom::CullMode::None,
    });
    ASSERT_TRUE(material);

    loom::TextureHandle color;
    loom::TextureHandle depth;
    renderer.graph().clear();
    renderer.graph().addPass("fill", [&](loom::PassBuilder& builder) {
        color = builder.createTexture(
            "color", loom::TextureDesc{
                         .format = loom::TextureFormat::RGBA8_UNORM,
                         .width = 64,
                         .height = 64,
                     });
        depth = builder.createDepth("depth", loom::DepthDesc{
                                                  .width = 64,
                                                  .height = 64,
                                              });
        builder.write(loom::ResourceHandle{color});
        builder.write(loom::ResourceHandle{depth});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                command_buffer.bindVertexBuffer(
                    0, mesh->get()->vertexBuffer());
                command_buffer.bindMaterial(material->view(),
                                            mesh->get()->vertexLayout());
                command_buffer.draw(3);
            });
    });
    renderer.graph().addPass("preserve", [&](loom::PassBuilder& builder) {
        builder.readWrite(loom::ResourceHandle{color});
        builder.readWrite(loom::ResourceHandle{depth});
        builder.setLoadOp(loom::LoadOp::Load, loom::LoadOp::Load);
    });
    renderer.graph().addPass("present", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{color});
        builder.writeSwapchain();
    });

    ASSERT_TRUE(color);
    ASSERT_TRUE(depth);

    renderer.beginFrame();
    renderer.endFrame();

    auto pixels = renderer.readTexture(color);
    ASSERT_TRUE(pixels);
    const size_t center = (32u * 64u + 32u) * 4u;
    EXPECT_GT(static_cast<int>((*pixels)[center + 0]), 200);
    EXPECT_LT(static_cast<int>((*pixels)[center + 2]), 120);
}

TEST(Renderer, MultiColorAttachmentsWriteEachOutput) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer mrt",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("mrt.frag.spv"),
        .cull_mode = loom::CullMode::None,
    });
    ASSERT_TRUE(material);

    loom::TextureHandle color;
    loom::TextureHandle aux;
    renderer.graph().clear();
    renderer.graph().addPass("gbuffer", [&](loom::PassBuilder& builder) {
        color = builder.createTexture(
            "color", loom::TextureDesc{
                         .format = loom::TextureFormat::RGBA8_UNORM,
                         .width = 64,
                         .height = 64,
                     });
        aux = builder.createTexture(
            "aux", loom::TextureDesc{
                       .format = loom::TextureFormat::RGBA8_UNORM,
                       .width = 64,
                       .height = 64,
                   });
        std::vector<loom::SubpassDesc> subpasses(1);
        subpasses[0].colors = {color, aux};
        subpasses[0].callback =
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                command_buffer.bindVertexBuffer(
                    0, mesh->get()->vertexBuffer());
                command_buffer.bindMaterial(material->view(),
                                            mesh->get()->vertexLayout());
                command_buffer.draw(3);
            };
        builder.setSubpasses(std::move(subpasses));
    });
    renderer.graph().addPass("present", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{color});
        builder.writeSwapchain();
    });

    ASSERT_TRUE(color);
    ASSERT_TRUE(aux);

    for (int frame = 0; frame < 3; ++frame) {
        renderer.beginFrame();
        renderer.endFrame();
    }

    auto color_pixels = renderer.readTexture(color);
    auto aux_pixels = renderer.readTexture(aux);
    ASSERT_TRUE(color_pixels);
    ASSERT_TRUE(aux_pixels);
    const size_t center = (32u * 64u + 32u) * 4u;
    EXPECT_GT(static_cast<int>((*color_pixels)[center + 0]), 200);
    EXPECT_GT(static_cast<int>((*color_pixels)[center + 1]), 90);
    EXPECT_GT(static_cast<int>((*aux_pixels)[center + 2]), 200);
    EXPECT_LT(static_cast<int>((*aux_pixels)[center + 0]), 100);
}

TEST(Renderer, UploadsSingleChannelTexture) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer single channel texture",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    std::vector<std::byte> pixels(16, std::byte{0x5A});
    auto texture = renderer.createTexture(
        loom::TextureDesc{
            .format = loom::TextureFormat::R8_UNORM,
            .width = 4,
            .height = 4,
        },
        pixels);
    ASSERT_TRUE(texture);

    auto readback = renderer.readTexture(texture->view());
    ASSERT_TRUE(readback);
    ASSERT_EQ(readback->size(), pixels.size());
    EXPECT_EQ(std::memcmp(readback->data(), pixels.data(), pixels.size()), 0);
}

TEST(Renderer, InstancedDrawUsesInstanceBuffer) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer instancing",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    loom::VertexLayout instance_layout;
    instance_layout.stride = static_cast<uint32_t>(sizeof(glm::mat4));
    instance_layout.input_rate = loom::VertexInputRate::PerInstance;
    instance_layout.attributes = {
        {3, loom::VertexFormat::FLOAT4, 0},
        {4, loom::VertexFormat::FLOAT4, 16},
        {5, loom::VertexFormat::FLOAT4, 32},
        {6, loom::VertexFormat::FLOAT4, 48},
    };

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("instance.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .instance_layout = instance_layout,
    });
    ASSERT_TRUE(material);
    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);

    std::vector<glm::mat4> transforms(4, glm::mat4(1.0f));
    auto instances = renderer.createBuffer(
        loom::BufferDesc{
            .size_bytes = transforms.size() * sizeof(glm::mat4),
            .usage_flags = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        },
        std::as_bytes(std::span<const glm::mat4>(transforms)));
    ASSERT_TRUE(instances);

    renderer.beginFrame();
    renderer.drawInstanced(mesh->view(), material->view(),
                           instances->view(),
                           static_cast<uint32_t>(transforms.size()));
    renderer.endFrame();
}

TEST(Renderer, ReportsPerPassGpuTimings) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer pass timings",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);
    if (!renderer.capabilities().timestamp_query) {
        GTEST_SKIP() << "GPU timestamps are not available";
    }

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
    });
    ASSERT_TRUE(material);

    for (uint32_t frame = 0; frame < 3; ++frame) {
        const loom::FrameContext context = renderer.beginFrame();
        renderer.draw(mesh->view(), material->view());
        renderer.endFrame();
        if (frame > 0) {
            const auto timings = context.gpuPassTimings();
            if (!timings.empty()) {
                EXPECT_FALSE(timings.front().name.empty());
                EXPECT_GE(timings.front().seconds, 0.0f);
            }
        }
    }

    const auto timings = renderer.gpuPassTimings();
    ASSERT_FALSE(timings.empty());
    EXPECT_FALSE(timings.front().name.empty());
    EXPECT_GE(timings.front().seconds, 0.0f);
}

TEST(Renderer, RecordedCommandsExecuteComputeWork) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer recorded commands",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto output = renderer.createBuffer(loom::BufferDesc{
        .size_bytes = sizeof(uint32_t),
        .usage_flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
    });
    ASSERT_TRUE(output);

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .compute_shader = testShader("write_value.comp.spv"),
        .storage_buffers = {{0}},
        .push_constants = {{0, static_cast<uint32_t>(sizeof(uint32_t))}},
    });
    ASSERT_TRUE(material);

    const uint32_t value = 0xC0FFEEu;
    ASSERT_TRUE(material->get()->setStorage(0, output->view()));
    ASSERT_TRUE(material->get()->setPushConstants(
        std::span<const std::byte>(
            reinterpret_cast<const std::byte*>(&value), sizeof(value))));

    auto commands = renderer.createRecordedCommands();
    ASSERT_TRUE(commands);
    auto recorded = renderer.recordCommands(
        commands->view(),
        [&material](loom::CommandBuffer& command_buffer,
                    const loom::FrameParams&) {
            computeOf(command_buffer).bindComputeMaterial(material->view());
            computeOf(command_buffer).dispatch(1, 1, 1);
        });
    ASSERT_TRUE(recorded);

    renderer.graph().clear();
    renderer.graph().addPass("secondary", [&](loom::PassBuilder& builder) {
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                secondaryOf(command_buffer).executeCommands(commands->view());
            });
    });
    renderer.graph().addPass("present", [](loom::PassBuilder& builder) {
        builder.writeSwapchain();
    });

    renderer.beginFrame();
    renderer.endFrame();
    loom::detail::rendererWaitIdle(renderer);

    ASSERT_TRUE((*output)->mappedData() != nullptr);
    EXPECT_EQ(*static_cast<const uint32_t*>((*output)->mappedData()), value);
}

TEST(Renderer, RecordsCommandBuffersOnWorkerThreads) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer threaded recording",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto make_work = [&](uint32_t value) {
        auto output = renderer.createBuffer(loom::BufferDesc{
            .size_bytes = sizeof(uint32_t),
            .usage_flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        });
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .compute_shader = testShader("write_value.comp.spv"),
            .storage_buffers = {{0}},
            .push_constants = {{0, static_cast<uint32_t>(sizeof(uint32_t))}},
        });
        auto commands = renderer.createRecordedCommands();
        return std::tuple{std::move(output), std::move(material),
                          std::move(commands), value};
    };

    auto first = make_work(0xAAAAu);
    auto second = make_work(0xBBBBu);
    ASSERT_TRUE(std::get<0>(first));
    ASSERT_TRUE(std::get<1>(first));
    ASSERT_TRUE(std::get<2>(first));
    ASSERT_TRUE(std::get<0>(second));
    ASSERT_TRUE(std::get<1>(second));
    ASSERT_TRUE(std::get<2>(second));

    {
        auto set = [](auto& work) {
            auto& [output, material, commands, value] = work;
            (void)material->get()->setStorage(0, output->view());
            (void)material->get()->setPushConstants(
                std::span<const std::byte>(
                    reinterpret_cast<const std::byte*>(&value),
                    sizeof(value)));
        };
        set(first);
        set(second);
    }

    auto record = [&renderer](auto& work) {
        auto& [output, material, commands, value] = work;
        (void)output;
        (void)value;
        return renderer.recordCommands(
            commands->view(),
            [&material](loom::CommandBuffer& command_buffer,
                        const loom::FrameParams&) {
                computeOf(command_buffer).bindComputeMaterial(material->view());
                computeOf(command_buffer).dispatch(1, 1, 1);
            });
    };

    loom::Expected<void, loom::Error> first_result;
    loom::Expected<void, loom::Error> second_result;
    std::thread first_thread([&]() { first_result = record(first); });
    std::thread second_thread([&]() { second_result = record(second); });
    first_thread.join();
    second_thread.join();
    ASSERT_TRUE(first_result);
    ASSERT_TRUE(second_result);

    renderer.graph().clear();
    renderer.graph().addPass("secondary", [&](loom::PassBuilder& builder) {
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                secondaryOf(command_buffer).executeCommands(
                    std::get<2>(first)->view());
                secondaryOf(command_buffer).executeCommands(
                    std::get<2>(second)->view());
            });
    });
    renderer.graph().addPass("present", [](loom::PassBuilder& builder) {
        builder.writeSwapchain();
    });

    renderer.beginFrame();
    renderer.endFrame();
    loom::detail::rendererWaitIdle(renderer);

    EXPECT_EQ(*static_cast<const uint32_t*>(
                  (*std::get<0>(first))->mappedData()),
              0xAAAAu);
    EXPECT_EQ(*static_cast<const uint32_t*>(
                  (*std::get<0>(second))->mappedData()),
              0xBBBBu);
}

TEST(Renderer, SharedMaterialUsesPerRecorderUniformSlices) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer uniform slices",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto output_result = renderer.createBuffer(loom::BufferDesc{
        .size_bytes = 2 * sizeof(uint32_t),
        .usage_flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
    });
    ASSERT_TRUE(output_result);
    auto output = std::move(output_result);

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .compute_shader = testShader("uniform_value.comp.spv"),
        .uniform_buffers = {{0, static_cast<uint32_t>(sizeof(uint32_t))}},
        .storage_buffers = {{1}},
        .push_constants = {{0, static_cast<uint32_t>(sizeof(uint32_t))}},
    });
    ASSERT_TRUE(material_result);
    auto material = std::move(material_result);
    ASSERT_TRUE(material->get()->setStorage(1, output->view()));

    auto commands_a = renderer.createRecordedCommands();
    auto commands_b = renderer.createRecordedCommands();
    ASSERT_TRUE(commands_a);
    ASSERT_TRUE(commands_b);

    const auto record = [&](uint32_t value, uint32_t index,
                            loom::RecordedCommandsHandle commands)
        -> loom::Expected<void, loom::Error> {
        const std::span<const uint32_t> value_span(&value, 1);
        if (auto set = material->get()->setUniform(
                0, std::as_bytes(value_span));
            !set) {
            return set.error();
        }
        const std::span<const uint32_t> index_span(&index, 1);
        if (auto set = material->get()->setPushConstants(
                std::as_bytes(index_span));
            !set) {
            return set.error();
        }
        return renderer.recordCommands(
            commands,
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                computeOf(command_buffer).bindComputeMaterial(material->view());
                computeOf(command_buffer).dispatch(1, 1, 1);
            });
    };

    ASSERT_TRUE(record(0xAAAAu, 0, commands_a->view()));
    ASSERT_TRUE(record(0xBBBBu, 1, commands_b->view()));

    renderer.graph().clear();
    renderer.graph().addPass("secondary", [&](loom::PassBuilder& builder) {
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                secondaryOf(command_buffer).executeCommands(commands_a->view());
                secondaryOf(command_buffer).executeCommands(commands_b->view());
            });
    });
    renderer.graph().addPass("present", [](loom::PassBuilder& builder) {
        builder.writeSwapchain();
    });

    renderer.beginFrame();
    renderer.endFrame();
    loom::detail::rendererWaitIdle(renderer);

    const auto* values =
        static_cast<const uint32_t*>((*output)->mappedData());
    ASSERT_NE(values, nullptr);
    EXPECT_EQ(values[0], 0xAAAAu);
    EXPECT_EQ(values[1], 0xBBBBu);
}

TEST(Renderer, CustomBlendStateRunsFrames) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer custom blend",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    loom::BlendState blend;
    blend.enable = true;
    blend.src_color = loom::BlendFactor::SrcAlpha;
    blend.dst_color = loom::BlendFactor::OneMinusSrcAlpha;
    blend.src_alpha = loom::BlendFactor::One;
    blend.dst_alpha = loom::BlendFactor::OneMinusSrcAlpha;

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .blend_state = blend,
    });
    ASSERT_TRUE(material);

    renderer.beginFrame();
    renderer.draw(mesh->view(), material->view());
    renderer.endFrame();
}

TEST(Renderer, PushDescriptorMaterialRunsFrames) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer push descriptors",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);
    if (!renderer.capabilities().push_descriptor) {
        GTEST_SKIP() << "VK_KHR_push_descriptor is not available";
    }

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .push_descriptors = true,
    });
    ASSERT_TRUE(material);

    for (uint32_t frame = 0; frame < 3; ++frame) {
        renderer.beginFrame();
        renderer.draw(mesh->view(), material->view());
        renderer.endFrame();
    }
}

TEST(Renderer, TexelBufferViewBindsToMaterial) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer texel buffer",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto texel_buffer = renderer.createBuffer(
        loom::BufferDesc{
            .size_bytes = 4 * 16,
            .usage_flags = VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT,
        });
    ASSERT_TRUE(texel_buffer);

    auto view = renderer.createBufferView(loom::BufferViewDesc{
        .buffer = texel_buffer->view(),
        .format = loom::TextureFormat::RGBA32_FLOAT,
        .type = loom::TexelBufferType::Uniform,
    });
    ASSERT_TRUE(view);

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .uniform_texel_buffers = {
            {4, loom::TextureFormat::RGBA32_FLOAT}},
    });
    ASSERT_TRUE(material);
    ASSERT_TRUE(material->get()->setBufferView(4, view->view()));

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);

    renderer.beginFrame();
    renderer.draw(mesh->view(), material->view());
    renderer.endFrame();
}

TEST(Renderer, MeshUploadsVertexBuffer) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer mesh upload",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    const loom::MeshData data = loom::builtin::meshes::triangle();
    auto mesh = renderer.createMesh(data);
    ASSERT_TRUE(mesh);

    loom::MeshOwner& owner = *mesh;
    const loom::detail::MeshGpuData& gpu =
        loom::detail::ResourceFactory::meshGpuData(*owner.get());
    EXPECT_TRUE(gpu.vertex_buffer != nullptr);
    EXPECT_TRUE(gpu.index_buffer == nullptr);
    EXPECT_EQ(gpu.vertex_bytes, data.vertex_data.size());
    EXPECT_EQ(gpu.index_bytes, 0u);
    EXPECT_TRUE(static_cast<bool>(gpu.destroy));

    EXPECT_EQ(owner->vertexLayout().stride, data.layout.stride);
    EXPECT_TRUE(owner->vertexBuffer());
    EXPECT_FALSE(owner->indexBuffer());
}

TEST(Renderer, MeshUploadsIndexedBuffers) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer indexed upload",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    const loom::MeshData data = loom::builtin::meshes::cube();
    auto mesh = renderer.createMesh(data);
    ASSERT_TRUE(mesh);

    loom::MeshOwner& owner = *mesh;
    const loom::detail::MeshGpuData& gpu =
        loom::detail::ResourceFactory::meshGpuData(*owner.get());
    EXPECT_TRUE(gpu.vertex_buffer != nullptr);
    EXPECT_TRUE(gpu.index_buffer != nullptr);
    EXPECT_EQ(gpu.vertex_bytes, data.vertex_data.size());
    EXPECT_EQ(gpu.index_bytes, data.indices.size() * sizeof(uint32_t));
    EXPECT_TRUE(static_cast<bool>(gpu.destroy));

    EXPECT_EQ(owner->vertexLayout().stride, data.layout.stride);
    EXPECT_TRUE(owner->vertexBuffer());
    EXPECT_TRUE(owner->indexBuffer());
}

TEST(Renderer, MeshDestroyAfterRendererIsSafe) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer mesh lifetime",
        .width = 640,
        .height = 480,
        .resizable = true,
    });

    loom::MeshOwner mesh_owner;
    {
        auto renderer_result = tryRenderer(window, loom::Profile::Simple());
        if (!renderer_result) {
            GTEST_SKIP() << "Renderer::create failed: "
                         << renderer_result.error().message;
        }
        loom::Renderer renderer = std::move(*renderer_result);

        auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
        ASSERT_TRUE(mesh);
        mesh_owner = std::move(*mesh);
    }

    EXPECT_TRUE(static_cast<bool>(mesh_owner));
}

TEST(Renderer, MaterialCreatesGpuResources) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer material gpu",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
    });
    ASSERT_TRUE(material);

    loom::MaterialOwner& owner = *material;
    const loom::detail::MaterialGpuData& gpu =
        loom::detail::ResourceFactory::materialGpuData(*owner.get());
    EXPECT_TRUE(gpu.vertex_shader != nullptr);
    EXPECT_TRUE(gpu.fragment_shader != nullptr);
    EXPECT_TRUE(gpu.descriptor_set_layout != nullptr);
    EXPECT_TRUE(gpu.pipeline_layout != nullptr);
    EXPECT_TRUE(static_cast<bool>(owner->pipeline()));
}

TEST(Renderer, MissingShaderFileFails) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer missing shader",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("missing.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
    });
    ASSERT_FALSE(material);
    EXPECT_EQ(material.error().code,
              loom::Error::Code::ShaderFileNotFound);
}

TEST(Renderer, DefaultForwardPassSubmitsItems) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer default forward",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto policy = std::make_unique<CountingRendererSubmitPolicy>();
    CountingRendererSubmitPolicy* policy_ptr = policy.get();
    auto replaced = renderer.setSubmitPolicy(std::move(policy));
    ASSERT_TRUE(replaced);

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
    });
    ASSERT_TRUE(material);

    renderer.beginFrame();
    renderer.draw(mesh->view(), material->view());
    renderer.endFrame();

    EXPECT_EQ(policy_ptr->calls, 1);
    EXPECT_EQ(policy_ptr->items, 1u);
}

TEST(Renderer, GraphResourcesCreateAndTransition) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer graph resources",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    renderer.graph().clear();
    loom::TextureHandle color;
    renderer.graph().addPass("offscreen", [&](loom::PassBuilder& builder) {
        color = builder.createTexture("color",
                                      loom::TextureDesc{.width = 64,
                                                        .height = 64});
        builder.write(loom::ResourceHandle{color});
    });
    renderer.graph().addPass("present", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{color});
        builder.writeSwapchain();
    });

    for (uint32_t frame = 1; frame <= 2; ++frame) {
        loom::FrameContext context = renderer.beginFrame();
        ASSERT_TRUE(context.frameIndex() == frame);
        renderer.endFrame();
    }

    const std::string json = renderer.graph().exportJson();
    EXPECT_NE(json.find("color_attachment"), std::string::npos);
    EXPECT_NE(json.find("sampled"), std::string::npos);
}

TEST(Renderer, GraphTextureArrayUsesArrayView) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer graph array texture",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    renderer.graph().clear();
    loom::TextureHandle array;
    renderer.graph().addPass("array", [&](loom::PassBuilder& builder) {
        array = builder.createTexture(
            "array", loom::TextureDesc{
                         .format = loom::TextureFormat::RGBA8_UNORM,
                         .width = 8,
                         .height = 8,
                         .array_layers = 2,
                     });
        builder.write(loom::ResourceHandle{array});
    });
    renderer.graph().addPass("present", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{array});
        builder.writeSwapchain();
    });

    renderer.beginFrame();
    renderer.endFrame();

    auto pixels = renderer.readTexture(array);
    ASSERT_TRUE(pixels);
    EXPECT_EQ(pixels->size(), 8u * 8u * 4u * 2u);
}

TEST(Renderer, PolicyChangeMidFrameIsRejected) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer mid frame",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    renderer.beginFrame();
    auto result = renderer.setSubmitPolicy(loom::createImmediateSubmitPolicy());
    ASSERT_TRUE(!result);
    ASSERT_TRUE(result.error().code == loom::Error::Code::PolicyChangeMidFrame);
    renderer.endFrame();
}

TEST(Renderer, LargeSceneRunsGpuDrivenFrames) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer large scene",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::LargeScene());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    loom::MeshData indexed = loom::builtin::meshes::triangle();
    indexed.indices = {0, 1, 2};
    ASSERT_TRUE(indexed.validate());
    auto mesh = renderer.createMesh(std::move(indexed));
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .requires_depth = true,
    });
    ASSERT_TRUE(material);

    for (uint32_t frame = 1; frame <= 4; ++frame) {
        loom::FrameContext context = renderer.beginFrame();
        ASSERT_TRUE(context.frameIndex() == frame);
        renderer.draw(mesh->view(), material->view(),
                      glm::translate(glm::mat4(1.0f),
                                     glm::vec3(static_cast<float>(frame), 0.0f,
                                               0.0f)));
        renderer.endFrame();
    }
}

TEST(Renderer, GpuDrivenReadbackReflectsCulling) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer gpu cull readback",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::LargeScene());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto backend = loom::detail::rendererGpuDrivenBackend(renderer);
    if (!backend || !backend->ready()) {
        GTEST_SKIP() << "GPU-driven backend is not available";
    }

    loom::Camera camera;
    camera.setPerspective(45.0f, 1.0f, 0.1f, 100.0f);
    camera.lookAt(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    loom::MeshData indexed = loom::builtin::meshes::triangle();
    indexed.indices = {0, 1, 2};
    ASSERT_TRUE(indexed.validate());
    auto mesh = renderer.createMesh(std::move(indexed));
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .requires_depth = true,
    });
    ASSERT_TRUE(material);

    loom::RenderItem visible;
    visible.mesh = mesh->view();
    visible.material = material->view();
    visible.bounds.min = glm::vec3(-0.5f, -0.5f, -2.5f);
    visible.bounds.max = glm::vec3(0.5f, 0.5f, -1.5f);

    loom::RenderItem visible_second = visible;
    visible_second.bounds.min = glm::vec3(0.2f, -0.5f, -2.5f);
    visible_second.bounds.max = glm::vec3(1.2f, 0.5f, -1.5f);

    loom::RenderItem culled = visible;
    culled.bounds.min = glm::vec3(99.0f, -0.5f, -2.5f);
    culled.bounds.max = glm::vec3(100.0f, 0.5f, -1.5f);

    const std::vector<loom::RenderItem> items = {visible, visible_second,
                                                 culled};
    renderer.submit(items);

    renderer.beginFrame();
    renderer.endFrame();

    loom::detail::GpuDrivenReadback readback;
    ASSERT_TRUE(backend->readbackCull(readback));
    ASSERT_GE(readback.item_count, 3u);
    EXPECT_EQ(readback.indirect_stride, 20u);
    ASSERT_GE(readback.commands.size(), 15u);

    const bool first_instance_supported =
        loom::detail::rendererSupportsDrawIndirectFirstInstance(renderer);
    EXPECT_EQ(readback.commands[0], 3u);
    EXPECT_EQ(readback.commands[1], 1u);
    EXPECT_EQ(readback.commands[4], 0u);
    EXPECT_EQ(readback.commands[5], 3u);
    EXPECT_EQ(readback.commands[9], first_instance_supported ? 1u : 0u);
    EXPECT_EQ(readback.commands[10], 0u);
    EXPECT_EQ(readback.commands[14], 0u);

    EXPECT_EQ(readback.visible_count, 2u);
    ASSERT_GE(readback.visible_indices.size(), 2u);
    EXPECT_EQ(readback.visible_indices[0], 0u);
    EXPECT_EQ(readback.visible_indices[1], 1u);
}

TEST(Renderer, GpuDrivenMergesVisibleRunIntoMultiInstanceCommand) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer multi instance indirect",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::LargeScene());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto backend = loom::detail::rendererGpuDrivenBackend(renderer);
    if (!backend || !backend->ready()) {
        GTEST_SKIP() << "GPU-driven backend is not available";
    }
    const bool first_instance =
        loom::detail::rendererSupportsDrawIndirectFirstInstance(renderer);
    if (!first_instance) {
        GTEST_SKIP() << "drawIndirectFirstInstance is not available";
    }

    loom::Camera camera;
    camera.setPerspective(45.0f, 1.0f, 0.1f, 100.0f);
    camera.lookAt(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    loom::MeshData indexed = loom::builtin::meshes::triangle();
    indexed.indices = {0, 1, 2};
    ASSERT_TRUE(indexed.validate());
    auto mesh = renderer.createMesh(std::move(indexed));
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("transform_storage.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .storage_buffers = {{3}},
        .item_transform_buffer_binding = 3,
        .requires_depth = true,
    });
    ASSERT_TRUE(material);

    loom::RenderItem item;
    item.mesh = mesh->view();
    item.material = material->view();
    item.bounds.min = glm::vec3(-0.5f, -0.5f, -2.5f);
    item.bounds.max = glm::vec3(0.5f, 0.5f, -1.5f);

    const std::vector<loom::RenderItem> items(3, item);
    renderer.submit(items);

    renderer.beginFrame();
    renderer.endFrame();

    loom::detail::GpuDrivenReadback readback;
    ASSERT_TRUE(backend->readbackCull(readback));
    ASSERT_GE(readback.commands.size(), 15u);

    EXPECT_EQ(readback.commands[0], 3u);
    EXPECT_EQ(readback.commands[1], 3u);
    EXPECT_EQ(readback.commands[4], 0u);
    EXPECT_EQ(readback.commands[5], 0u);
    EXPECT_EQ(readback.commands[6], 0u);
    EXPECT_EQ(readback.commands[10], 0u);
    EXPECT_EQ(readback.visible_count, 3u);
    ASSERT_GE(readback.visible_indices.size(), 3u);
    EXPECT_EQ(readback.visible_indices[0], 0u);
    EXPECT_EQ(readback.visible_indices[1], 1u);
    EXPECT_EQ(readback.visible_indices[2], 2u);
}

TEST(Renderer, GpuDrivenFallsBackWhenRunIsPartiallyCulled) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer multi instance partial cull",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::LargeScene());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto backend = loom::detail::rendererGpuDrivenBackend(renderer);
    if (!backend || !backend->ready()) {
        GTEST_SKIP() << "GPU-driven backend is not available";
    }
    if (!loom::detail::rendererSupportsDrawIndirectFirstInstance(renderer)) {
        GTEST_SKIP() << "drawIndirectFirstInstance is not available";
    }

    loom::Camera camera;
    camera.setPerspective(45.0f, 1.0f, 0.1f, 100.0f);
    camera.lookAt(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -1.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    loom::MeshData indexed = loom::builtin::meshes::triangle();
    indexed.indices = {0, 1, 2};
    ASSERT_TRUE(indexed.validate());
    auto mesh = renderer.createMesh(std::move(indexed));
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("transform_storage.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .storage_buffers = {{3}},
        .item_transform_buffer_binding = 3,
        .requires_depth = true,
    });
    ASSERT_TRUE(material);

    loom::RenderItem item;
    item.mesh = mesh->view();
    item.material = material->view();
    item.bounds.min = glm::vec3(-0.5f, -0.5f, -2.5f);
    item.bounds.max = glm::vec3(0.5f, 0.5f, -1.5f);

    loom::RenderItem culled = item;
    culled.bounds.min = glm::vec3(99.0f);
    culled.bounds.max = glm::vec3(100.0f);

    const std::vector<loom::RenderItem> items = {item, culled, item};
    renderer.submit(items);

    renderer.beginFrame();
    renderer.endFrame();

    loom::detail::GpuDrivenReadback readback;
    ASSERT_TRUE(backend->readbackCull(readback));
    ASSERT_GE(readback.commands.size(), 15u);
    EXPECT_EQ(readback.commands[1], 1u);
    EXPECT_EQ(readback.commands[5], 0u);
    EXPECT_EQ(readback.commands[6], 0u);
    EXPECT_EQ(readback.commands[11], 1u);
    EXPECT_EQ(readback.visible_count, 2u);
    ASSERT_GE(readback.visible_indices.size(), 2u);
    EXPECT_EQ(readback.visible_indices[0], 0u);
    EXPECT_EQ(readback.visible_indices[1], 2u);
}

TEST(Renderer, MaterialSupportsStorageBufferAndPushConstants) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer material storage",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    loom::BufferHandle storage;
    renderer.graph().clear();
    renderer.graph().addPass("forward", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle depth =
            builder.createDepth("depth", loom::DepthDesc{});
        storage = builder.createBuffer(
            "storage",
            loom::BufferDesc{
                .size_bytes = 256,
                .usage_flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            });
        builder.write(loom::ResourceHandle{depth});
        builder.read(loom::ResourceHandle{storage});
        builder.writeSwapchain();
        builder.submitItems();
    });

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .storage_buffers = {{2}},
        .push_constants = {{0, 16}},
        .requires_depth = true,
    });
    ASSERT_TRUE(material);

    auto bound = material->get()->setStorage(2, storage);
    ASSERT_TRUE(bound);
    std::byte push_data[16]{};
    auto pushed = material->get()->setPushConstants(
        std::span<const std::byte>(push_data));
    ASSERT_TRUE(pushed);

    for (uint32_t frame = 1; frame <= 2; ++frame) {
        loom::FrameContext context = renderer.beginFrame();
        ASSERT_TRUE(context.frameIndex() == frame);
        renderer.draw(mesh->view(), material->view());
        renderer.endFrame();
    }

    ASSERT_TRUE(storage);
    EXPECT_TRUE(storage.get()->nativeHandle() != nullptr);
}

TEST(Renderer, MaterialSupportsGeometryShader) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer geometry shader",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .geometry_shader = testShader("passthrough.geom.spv"),
    });
    if (!material) {
        GTEST_SKIP() << "geometry shaders are not supported: "
                     << material.error().message;
    }

    const loom::detail::MaterialGpuData& gpu =
        loom::detail::ResourceFactory::materialGpuData(*material->get());
    EXPECT_TRUE(gpu.geometry_shader != nullptr);

    for (uint32_t frame = 1; frame <= 2; ++frame) {
        renderer.beginFrame();
        renderer.draw(mesh->view(), material->view());
        renderer.endFrame();
    }
}

TEST(Renderer, MaterialSupportsTessellationShaders) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer tessellation shaders",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .tessellation_control_shader = testShader("passthrough.tesc.spv"),
        .tessellation_evaluation_shader = testShader("passthrough.tese.spv"),
    });
    if (!material) {
        GTEST_SKIP() << "tessellation shaders are not supported: "
                     << material.error().message;
    }

    const loom::detail::MaterialGpuData& gpu =
        loom::detail::ResourceFactory::materialGpuData(*material->get());
    EXPECT_TRUE(gpu.tessellation_control_shader != nullptr);
    EXPECT_TRUE(gpu.tessellation_evaluation_shader != nullptr);
    EXPECT_EQ(gpu.patch_control_points, 3u);

    for (uint32_t frame = 1; frame <= 2; ++frame) {
        renderer.beginFrame();
        renderer.draw(mesh->view(), material->view());
        renderer.endFrame();
    }
}

TEST(Renderer, VulkanBuffersUseAllocatorPolicy) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer allocator policy",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    if (!loom::detail::rendererGpuAllocatorActive(renderer)) {
        GTEST_SKIP() << "allocator policy is not GPU-backed";
    }

    const size_t before = loom::detail::rendererPolicyAllocationCount(renderer);
    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    EXPECT_GT(loom::detail::rendererPolicyAllocationCount(renderer), before);

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
    });
    ASSERT_TRUE(material);
    EXPECT_GT(loom::detail::rendererPolicyAllocationCount(renderer), before);

    loom::BufferHandle graph_buffer;
    loom::TextureHandle graph_texture;
    renderer.graph().clear();
    renderer.graph().addPass("forward", [&](loom::PassBuilder& builder) {
        graph_buffer = builder.createBuffer(
            "graph_buffer",
            loom::BufferDesc{
                .size_bytes = 256,
                .usage_flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            });
        graph_texture = builder.createTexture(
            "graph_texture", loom::TextureDesc{.width = 64, .height = 64});
        builder.readWrite(loom::ResourceHandle{graph_buffer});
        builder.readWrite(loom::ResourceHandle{graph_texture});
        builder.writeSwapchain();
    });

    const size_t before_graph =
        loom::detail::rendererPolicyAllocationCount(renderer);
    renderer.beginFrame();
    renderer.endFrame();
    EXPECT_GE(loom::detail::rendererPolicyAllocationCount(renderer),
              before_graph + 2);
}

TEST(Renderer, MaterialUsesPerItemTransformStorage) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer item transform storage",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto no_cull = renderer.setCullPolicy(loom::createNoneCullPolicy());
    ASSERT_TRUE(no_cull);

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("transform_storage.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .storage_buffers = {{3}},
        .item_transform_buffer_binding = 3,
        .cull_mode = loom::CullMode::None,
    });
    ASSERT_TRUE(material);

    renderer.beginFrame();
    renderer.draw(mesh->view(), material->view(),
                  glm::translate(glm::mat4(1.0f),
                                 glm::vec3(0.0f, 0.0f, -2.0f)));
    renderer.draw(mesh->view(), material->view(),
                  glm::translate(glm::mat4(1.0f),
                                 glm::vec3(0.3f, 0.0f, -2.0f)));
    renderer.endFrame();

    bool found_transform_binding = false;
    for (const loom::Material::Binding& binding :
         material->get()->bindings()) {
        if (binding.binding == 3 &&
            std::holds_alternative<loom::BufferHandle>(binding.resource)) {
            found_transform_binding = true;
        }
    }
    EXPECT_TRUE(found_transform_binding);

    renderer.beginFrame();
    renderer.draw(mesh->view(), material->view());
    renderer.endFrame();
}

TEST(Renderer, SharedMaterialUsesPerDrawUniformSlices) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer uniform slices",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto no_cull = renderer.setCullPolicy(loom::createNoneCullPolicy());
    ASSERT_TRUE(no_cull);

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))}},
    });
    ASSERT_TRUE(material);

    const glm::mat4 first_transform =
        glm::translate(glm::mat4(1.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::mat4 second_transform =
        glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 2.0f, 0.0f));

    renderer.beginFrame();
    renderer.draw(mesh->view(), material->view(), first_transform);
    renderer.draw(mesh->view(), material->view(), second_transform);
    renderer.endFrame();

    loom::detail::rendererWaitIdle(renderer);

    const loom::detail::MaterialGpuData& gpu =
        loom::detail::ResourceFactory::materialGpuData(*material->get());
    ASSERT_EQ(gpu.uniform_buffers.size(), 1u);
    const loom::detail::MaterialUniformBuffer& uniform =
        gpu.uniform_buffers[0];
    ASSERT_TRUE(uniform.mapped != nullptr);
    ASSERT_EQ(uniform.size, sizeof(glm::mat4));
    ASSERT_GE(uniform.stride, uniform.size);

    glm::mat4 recorded_first{0.0f};
    glm::mat4 recorded_second{0.0f};
    std::memcpy(&recorded_first, uniform.mapped, sizeof(glm::mat4));
    std::memcpy(&recorded_second,
                static_cast<const std::byte*>(uniform.mapped) + uniform.stride,
                sizeof(glm::mat4));

    EXPECT_TRUE(recorded_first == first_transform);
    EXPECT_TRUE(recorded_second == second_transform);
}

TEST(Renderer, ComputePassWritesStorageBuffer) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer compute pass",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .compute_shader = testShader("write_value.comp.spv"),
        .storage_buffers = {{0}},
        .push_constants = {{0, sizeof(uint32_t)}},
    });
    ASSERT_TRUE(material);

    const uint32_t value = 0xABCD1234u;
    auto pushed = material->get()->setPushConstants(std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(&value), sizeof(value)));
    ASSERT_TRUE(pushed);

    loom::BufferHandle output;
    renderer.graph().clear();
    renderer.graph().addPass("compute", [&](loom::PassBuilder& builder) {
        output = builder.createBuffer(
            "output",
            loom::BufferDesc{
                .size_bytes = 16,
                .usage_flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            });
        builder.readWrite(loom::ResourceHandle{output});
        builder.setCallback([&material](loom::CommandBuffer& command_buffer,
                                        const loom::FrameParams&) {
            computeOf(command_buffer).bindComputeMaterial(material->view());
            computeOf(command_buffer).dispatch(1, 1, 1);
        });
    });
    renderer.graph().addPass("present", [](loom::PassBuilder& builder) {
        builder.writeSwapchain();
    });

    ASSERT_TRUE(output);
    auto bound = material->get()->setStorage(0, output);
    ASSERT_TRUE(bound);

    renderer.beginFrame();
    renderer.endFrame();

    loom::detail::rendererWaitIdle(renderer);
    ASSERT_TRUE(output.get()->mappedData() != nullptr);
    const uint32_t written =
        *static_cast<const uint32_t*>(output.get()->mappedData());
    EXPECT_EQ(written, value);
}

TEST(Renderer, GraphStorageAndIndirectBuffersAreMapped) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer storage buffers",
        .width = 640,
        .height = 480,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    loom::BufferHandle storage;
    loom::BufferHandle indirect;
    renderer.graph().clear();
    renderer.graph().addPass("forward", [&](loom::PassBuilder& builder) {
        storage = builder.createBuffer(
            "storage",
            loom::BufferDesc{
                .size_bytes = 256,
                .usage_flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            });
        indirect = builder.createBuffer(
            "indirect",
            loom::BufferDesc{
                .size_bytes = 64,
                .usage_flags = VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
                               VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            });
        builder.readWrite(loom::ResourceHandle{storage});
        builder.read(loom::ResourceHandle{indirect});
        builder.writeSwapchain();
    });

    renderer.beginFrame();
    renderer.endFrame();

    ASSERT_TRUE(storage);
    ASSERT_TRUE(indirect);
    EXPECT_TRUE(storage.get()->nativeHandle() != nullptr);
    EXPECT_TRUE(indirect.get()->nativeHandle() != nullptr);
    EXPECT_TRUE(storage.get()->mappedData() != nullptr);
    EXPECT_TRUE(indirect.get()->mappedData() != nullptr);
    EXPECT_EQ(storage.get()->sizeBytes(), 256u);
    EXPECT_EQ(indirect.get()->sizeBytes(), 64u);

    const uint32_t pattern = 0x12345678u;
    std::memcpy(storage.get()->mappedData(), &pattern, sizeof(pattern));
    EXPECT_EQ(*static_cast<const uint32_t*>(storage.get()->mappedData()),
              pattern);
}

TEST(Renderer, AsyncBufferUploadCompletes) {
    auto renderer_result =
        loom::Renderer::createHeadless(64, 64, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::createHeadless failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    const uint32_t values[4] = {1u, 2u, 3u, 4u};
    auto uploaded = renderer.uploadBufferAsync(
        loom::BufferDesc{
            .size_bytes = sizeof(values),
            .usage_flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        },
        std::as_bytes(std::span<const uint32_t>(values)));
    ASSERT_TRUE(uploaded);
    ASSERT_TRUE(uploaded->buffer);
    EXPECT_NE(uploaded->token, 0u);

    EXPECT_TRUE(renderer.waitAsyncUpload(uploaded->token));
    renderer.beginFrame();
    renderer.endFrame();
    renderer.pollAsyncUploads();
}

TEST(Renderer, AsyncComputeSubmissionCompletes) {
    auto renderer_result =
        loom::Renderer::createHeadless(64, 64, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::createHeadless failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);
    if (!renderer.capabilities().compute) {
        GTEST_SKIP() << "compute is not supported";
    }

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .compute_shader = testShader("write_value.comp.spv"),
        .storage_buffers = {{0}},
        .push_constants = {{0, sizeof(uint32_t)}},
    });
    ASSERT_TRUE(material);

    const uint32_t value = 0x0BADF00Du;
    ASSERT_TRUE(material->get()->setPushConstants(std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(&value), sizeof(value))));

    auto output = renderer.createBuffer(loom::BufferDesc{
        .size_bytes = 16,
        .usage_flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
    });
    ASSERT_TRUE(output);
    ASSERT_TRUE(material->get()->setStorage(0, output->view()));

    auto token = renderer.enqueueAsyncCompute(
        [&](loom::CommandBuffer& command_buffer) {
            computeOf(command_buffer).bindComputeMaterial(material->view());
            computeOf(command_buffer).dispatch(1, 1, 1);
        });
    ASSERT_TRUE(token);
    EXPECT_TRUE(renderer.waitAsyncCompute(*token));

    const uint32_t written =
        *static_cast<const uint32_t*>(output->get()->mappedData());
    EXPECT_EQ(written, value);
}

TEST(Renderer, DescriptorIndexingCapabilityCanBeDisabled) {
    ScopedEnvVar disable("LOOM_DISABLE_DESCRIPTOR_INDEXING", "1");
    auto renderer_result =
        loom::Renderer::createHeadless(64, 64, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::createHeadless failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);
    EXPECT_FALSE(renderer.capabilities().runtime_descriptor_array);

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .image_views = {{.binding = 0,
                         .descriptor_count = 1,
                         .sampler = {},
                         .runtime_array = true,
                         .max_descriptors = 8}},
    });
    ASSERT_TRUE(material);
}
TEST(Renderer, AsyncTextureUploadCompletes) {
    auto renderer_result =
        loom::Renderer::createHeadless(64, 64, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::createHeadless failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    std::vector<std::byte> pixels(4 * 4 * 4);
    for (std::size_t i = 0; i < pixels.size(); i += 4) {
        pixels[i + 0] = std::byte{0x20};
        pixels[i + 1] = std::byte{0x80};
        pixels[i + 2] = std::byte{0xE0};
        pixels[i + 3] = std::byte{0xFF};
    }

    auto uploaded = renderer.uploadTextureAsync(
        loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                          .width = 4,
                          .height = 4},
        std::span<const std::byte>(pixels));
    ASSERT_TRUE(uploaded);
    ASSERT_TRUE(uploaded->texture);
    EXPECT_NE(uploaded->token, 0u);
    ASSERT_TRUE(renderer.waitAsyncUpload(uploaded->token));
    renderer.beginFrame();
    renderer.endFrame();
    loom::detail::rendererWaitIdle(renderer);

    auto readback = renderer.readTexture(uploaded->texture.view());
    ASSERT_TRUE(readback);
    ASSERT_EQ(readback->size(), pixels.size());
    EXPECT_EQ(std::memcmp(readback->data(), pixels.data(), pixels.size()), 0);
}
TEST(Renderer, GraphAsyncComputePassWritesStorageBuffer) {
    auto renderer_result =
        loom::Renderer::createHeadless(64, 64, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::createHeadless failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);
    if (!renderer.capabilities().compute) {
        GTEST_SKIP() << "compute is not supported";
    }

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .compute_shader = testShader("write_value.comp.spv"),
        .storage_buffers = {{0}},
        .push_constants = {{0, sizeof(uint32_t)}},
    });
    ASSERT_TRUE(material);
    const uint32_t value = 0x13572468u;
    ASSERT_TRUE(material->get()->setPushConstants(std::span<const std::byte>(
        reinterpret_cast<const std::byte*>(&value), sizeof(value))));

    loom::BufferHandle output;
    renderer.graph().clear();
    renderer.graph().addPass("async_compute", [&](loom::PassBuilder& builder) {
        output = builder.createBuffer(
            "async_output",
            loom::BufferDesc{
                .size_bytes = 16,
                .usage_flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            });
        builder.readWrite(loom::ResourceHandle{output});
        builder.setComputeQueue();
        builder.setCallback([&material](loom::CommandBuffer& command_buffer,
                                        const loom::FrameParams&) {
            computeOf(command_buffer).bindComputeMaterial(material->view());
            computeOf(command_buffer).dispatch(1, 1, 1);
        });
    });

    ASSERT_TRUE(output);
    ASSERT_TRUE(material->get()->setStorage(0, output));

    renderer.beginFrame();
    renderer.endFrame();
    loom::detail::rendererWaitIdle(renderer);

    ASSERT_TRUE(output.get()->mappedData() != nullptr);
    EXPECT_EQ(*static_cast<const uint32_t*>(output.get()->mappedData()),
              value);
}
TEST(Renderer, StorageImageRuntimeArrayFeedsGraphicsPass) {
    auto renderer_result =
        loom::Renderer::createHeadless(8, 8, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::createHeadless failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);
    if (!renderer.capabilities().runtime_descriptor_array) {
        GTEST_SKIP() << "runtime descriptor arrays are not supported";
    }

    auto compute_material = renderer.createMaterial(loom::MaterialDesc{
        .compute_shader = testShader("storage_image.comp.spv"),
        .storage_images = {{.binding = 0,
                            .format = loom::TextureFormat::RGBA8_UNORM,
                            .runtime_array = true,
                            .max_descriptors = 4}},
    });
    ASSERT_TRUE(compute_material);
    auto graphics_material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("storage_sample.frag.spv"),
        .image_views = {{0}},
        .depth_test = false,
        .depth_write = false,
        .cull_mode = loom::CullMode::None,
    });
    ASSERT_TRUE(graphics_material);
    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);

    loom::TextureHandle target;
    loom::TextureHandle offscreen;
    renderer.graph().clear();
    renderer.graph().addPass("storage_write", [&](loom::PassBuilder& builder) {
        target = builder.createTexture(
            "storage_target",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                              .width = 4,
                              .height = 4,
                              .storage_image = true});
        builder.writeStorage(loom::ResourceHandle{target});
        builder.setComputeQueue();
        builder.setCallback([&compute_material](
                                loom::CommandBuffer& command_buffer,
                                const loom::FrameParams&) {
            computeOf(command_buffer).bindComputeMaterial(
                compute_material->view());
            computeOf(command_buffer).dispatch(1, 1, 1);
        });
    });
    renderer.graph().addPass("storage_read", [&](loom::PassBuilder& builder) {
        offscreen = builder.createTexture(
            "storage_offscreen",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                              .width = 8,
                              .height = 8});
        builder.read(loom::ResourceHandle{target});
        builder.write(loom::ResourceHandle{offscreen});
        builder.setCallback([&](loom::CommandBuffer& command_buffer,
                                const loom::FrameParams&) {
            const loom::Mesh& draw_mesh = *mesh->get();
            command_buffer.bindVertexBuffer(0, draw_mesh.vertexBuffer());
            command_buffer.bindMaterial(graphics_material->view(),
                                        draw_mesh.vertexLayout());
            command_buffer.draw(
                static_cast<uint32_t>(draw_mesh.vertexCount()));
        });
    });
    renderer.graph().addPass("storage_present", [&](loom::PassBuilder& builder) {
        const loom::TextureHandle dummy = builder.createTexture(
            "storage_dummy",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                              .width = 1,
                              .height = 1});
        builder.read(loom::ResourceHandle{offscreen});
        builder.write(loom::ResourceHandle{dummy});
        builder.setCallback(
            [](loom::CommandBuffer&, const loom::FrameParams&) {});
    });

    const loom::TextureHandle storage_targets[1] = {target};
    ASSERT_TRUE(compute_material->get()->setStorageImages(
        0, std::span<const loom::TextureHandle>(storage_targets)));
    ASSERT_TRUE(graphics_material->get()->setTexture(0, target));

    renderer.beginFrame();
    renderer.endFrame();
    loom::detail::rendererWaitIdle(renderer);

    auto readback = renderer.readTexture(offscreen);
    ASSERT_TRUE(readback);
    bool saw_red = false;
    const std::span<const std::byte> bytes(*readback);
    for (std::size_t i = 0; i + 3 < bytes.size(); i += 4) {
        const int red = std::to_integer<int>(bytes[i]);
        const int green = std::to_integer<int>(bytes[i + 1]);
        if (red > 150 && green < 100) {
            saw_red = true;
            break;
        }
    }
    EXPECT_TRUE(saw_red);
}
TEST(Renderer, SharedMaterialKeepsPerDrawTextureBindings) {
    auto renderer_result =
        loom::Renderer::createHeadless(8, 8, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::createHeadless failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("storage_sample.frag.spv"),
        .image_views = {{0}},
        .depth_test = false,
        .depth_write = false,
        .cull_mode = loom::CullMode::None,
    });
    ASSERT_TRUE(material);
    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);

    const auto make_texture = [&renderer](std::uint8_t red, std::uint8_t green,
                                          std::uint8_t blue) {
        const std::array<std::byte, 4> pixels{
            std::byte{red}, std::byte{green}, std::byte{blue}, std::byte{255}};
        return renderer.createTexture(
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                              .width = 1,
                              .height = 1},
            std::span<const std::byte>(pixels));
    };
    auto red = make_texture(255, 0, 0);
    auto green = make_texture(0, 255, 0);
    ASSERT_TRUE(red);
    ASSERT_TRUE(green);

    loom::TextureHandle first_target;
    loom::TextureHandle second_target;
    renderer.graph().clear();
    renderer.graph().addPass("red", [&](loom::PassBuilder& builder) {
        first_target = builder.createTexture(
            "first_target",
            loom::TextureDesc{
                .format = loom::TextureFormat::RGBA8_UNORM,
                .width = 8,
                .height = 8,
            });
        builder.write(loom::ResourceHandle{first_target});
        builder.setCallback([&](loom::CommandBuffer& command_buffer,
                                const loom::FrameParams&) {
            const loom::Mesh& draw_mesh = *mesh->get();
            material->get()->setTexture(0, red->view());
            command_buffer.bindVertexBuffer(0, draw_mesh.vertexBuffer());
            command_buffer.bindMaterial(material->view(),
                                        draw_mesh.vertexLayout());
            command_buffer.draw(
                static_cast<uint32_t>(draw_mesh.vertexCount()));
        });
    });
    renderer.graph().addPass("green", [&](loom::PassBuilder& builder) {
        second_target = builder.createTexture(
            "second_target",
            loom::TextureDesc{
                .format = loom::TextureFormat::RGBA8_UNORM,
                .width = 8,
                .height = 8,
            });
        builder.write(loom::ResourceHandle{second_target});
        builder.setCallback([&](loom::CommandBuffer& command_buffer,
                                const loom::FrameParams&) {
            const loom::Mesh& draw_mesh = *mesh->get();
            material->get()->setTexture(0, green->view());
            command_buffer.bindVertexBuffer(0, draw_mesh.vertexBuffer());
            command_buffer.bindMaterial(material->view(),
                                        draw_mesh.vertexLayout());
            command_buffer.draw(
                static_cast<uint32_t>(draw_mesh.vertexCount()));
        });
    });

    renderer.beginFrame();
    renderer.endFrame();
    loom::detail::rendererWaitIdle(renderer);

    const auto center = [](std::span<const std::byte> bytes) {
        const std::size_t index = (4u * 8u + 4u) * 4u;
        if (index + 2 >= bytes.size()) {
            return std::array<int, 3>{-1, -1, -1};
        }
        return std::array<int, 3>{std::to_integer<int>(bytes[index]),
                                  std::to_integer<int>(bytes[index + 1]),
                                  std::to_integer<int>(bytes[index + 2])};
    };

    auto first_readback = renderer.readTexture(first_target);
    auto second_readback = renderer.readTexture(second_target);
    ASSERT_TRUE(first_readback);
    ASSERT_TRUE(second_readback);
    const auto first_pixel = center(*first_readback);
    const auto second_pixel = center(*second_readback);
    EXPECT_GT(first_pixel[0], 150);
    EXPECT_LT(first_pixel[1], 100);
    EXPECT_GT(second_pixel[1], 150);
    EXPECT_LT(second_pixel[0], 100);
}

TEST(Renderer, BackendPolicySelectsRenderPathAtCreation) {
    auto renderer_result =
        loom::Renderer::createHeadless(8, 8, loom::Profile::Compatible());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::createHeadless failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);
    EXPECT_FALSE(renderer.capabilities().dynamic_rendering);
    EXPECT_TRUE(renderer.capabilities().subpass_input);

    auto path_change = renderer.setBackendPolicy(
        loom::createDynamicRenderingBackend());
    EXPECT_FALSE(path_change);
    EXPECT_EQ(path_change.error().code,
              loom::Error::Code::InvalidPolicyCombination);
}

TEST(Renderer, PresentPolicyResolveModeSelectsSwapchainMode) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer present policy",
        .width = 640,
        .height = 480,
        .resizable = true,
    });

    auto policy = std::make_unique<CountingFifoPresentPolicy>();
    CountingFifoPresentPolicy* observer = policy.get();
    loom::Profile profile = loom::Profile::Simple();
    profile.present = std::move(policy);

    auto renderer_result = tryRenderer(window, std::move(profile));
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);
    EXPECT_GT(observer->resolve_calls, 0);

    auto replacement = std::make_unique<CountingFifoPresentPolicy>();
    CountingFifoPresentPolicy* replacement_observer = replacement.get();
    auto replaced = renderer.setPresentPolicy(std::move(replacement));
    ASSERT_TRUE(replaced);

    const int calls_before = replacement_observer->resolve_calls;
    loom::FrameContext context = renderer.beginFrame();
    ASSERT_TRUE(context.isValid());
    renderer.endFrame();
    EXPECT_GT(replacement_observer->resolve_calls, calls_before);
}

TEST(Renderer, FrameContextValidityTracksFrame) {
    auto renderer_result =
        loom::Renderer::createHeadless(8, 8, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::createHeadless failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    const loom::FrameContext context = renderer.beginFrame();
    EXPECT_TRUE(context.isValid());
    EXPECT_TRUE(static_cast<bool>(context));
    renderer.endFrame();
    EXPECT_FALSE(context.isValid());
    EXPECT_FALSE(static_cast<bool>(context));
}

TEST(Renderer, DeferredDeletionWaitsForFrameCompletion) {
    auto renderer_result =
        loom::Renderer::createHeadless(8, 8, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::createHeadless failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    renderer.graph().addPass("forward", [](loom::PassBuilder& builder) {
        const loom::TextureHandle target = builder.createTexture(
            "target",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                              .width = 1,
                              .height = 1});
        builder.write(loom::ResourceHandle{target});
    });

    int calls = 0;
    for (int frame = 0; frame < 3; ++frame) {
        loom::FrameContext context = renderer.beginFrame();
        if (frame == 0) {
            context.deletionQueue().push([&calls] { ++calls; });
        }
        renderer.endFrame();
        if (frame < 2) {
            EXPECT_EQ(calls, 0);
        }
    }
    EXPECT_EQ(calls, 1);
}

TEST(Renderer, AsyncBufferUploadWorksWithVmaAllocatorPolicy) {
    auto renderer_result =
        loom::Renderer::createHeadless(64, 64, loom::Profile::LargeScene());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::createHeadless failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    const uint32_t values[4] = {9u, 8u, 7u, 6u};
    auto uploaded = renderer.uploadBufferAsync(
        loom::BufferDesc{
            .size_bytes = sizeof(values),
            .usage_flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        },
        std::as_bytes(std::span<const uint32_t>(values)));
    ASSERT_TRUE(uploaded);
    ASSERT_TRUE(uploaded->buffer);
    EXPECT_TRUE(renderer.waitAsyncUpload(uploaded->token));
}
TEST(Renderer, MaterialSupportsPerElementSamplers) {
    auto renderer_result =
        loom::Renderer::createHeadless(64, 64, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::createHeadless failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    std::vector<std::byte> pixels(4);
    auto first = renderer.createTexture(
        loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                          .width = 1,
                          .height = 1},
        std::span<const std::byte>(pixels));
    auto second = renderer.createTexture(
        loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                          .width = 1,
                          .height = 1},
        std::span<const std::byte>(pixels));
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .image_views = {{.binding = 0,
                         .descriptor_count = 2,
                         .sampler = {},
                         .element_samplers = {
                             loom::SamplerDesc{
                                 .mag_filter = loom::FilterMode::Nearest,
                                 .min_filter = loom::FilterMode::Nearest},
                             loom::SamplerDesc{}}}},
    });
    ASSERT_TRUE(material);
    const loom::TextureHandle textures[2] = {first->view(), second->view()};
    EXPECT_TRUE(material->get()->setTextures(
        0, std::span<const loom::TextureHandle>(textures)));
}
TEST(Renderer, DedicatedQueuesFallBackWhenDisabled) {
    ScopedEnvVar disable_transfer("LOOM_DISABLE_DEDICATED_TRANSFER_QUEUE",
                                  "1");
    ScopedEnvVar disable_compute("LOOM_DISABLE_DEDICATED_COMPUTE_QUEUE",
                                 "1");
    auto renderer_result =
        loom::Renderer::createHeadless(64, 64, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::createHeadless failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);
    EXPECT_FALSE(renderer.capabilities().dedicated_transfer_queue);
    EXPECT_FALSE(renderer.capabilities().dedicated_compute_queue);

    const uint32_t values[2] = {4u, 2u};
    auto uploaded = renderer.uploadBufferAsync(
        loom::BufferDesc{
            .size_bytes = sizeof(values),
            .usage_flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        },
        std::as_bytes(std::span<const uint32_t>(values)));
    ASSERT_TRUE(uploaded);
    EXPECT_TRUE(renderer.waitAsyncUpload(uploaded->token));

    if (renderer.capabilities().compute) {
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .compute_shader = testShader("write_value.comp.spv"),
            .storage_buffers = {{0}},
            .push_constants = {{0, sizeof(uint32_t)}},
        });
        ASSERT_TRUE(material);
        auto output = renderer.createBuffer(loom::BufferDesc{
            .size_bytes = 16,
            .usage_flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        });
        ASSERT_TRUE(output);
        ASSERT_TRUE(material->get()->setStorage(0, output->view()));
        const uint32_t push_value = 1u;
        ASSERT_TRUE(material->get()->setPushConstants(
            std::span<const std::byte>(
                reinterpret_cast<const std::byte*>(&push_value),
                sizeof(push_value))));
        auto token = renderer.enqueueAsyncCompute(
            [&](loom::CommandBuffer& command_buffer) {
                computeOf(command_buffer).bindComputeMaterial(
                    material->view());
                computeOf(command_buffer).dispatch(1, 1, 1);
            });
        ASSERT_TRUE(token);
        EXPECT_TRUE(renderer.waitAsyncCompute(*token));
    }
}

TEST(Renderer, FeatureGatesCanBeDisabled) {
    ScopedEnvVar disable_indexing("LOOM_DISABLE_DESCRIPTOR_INDEXING", "1");
    ScopedEnvVar disable_push("LOOM_DISABLE_PUSH_DESCRIPTOR", "1");
    ScopedEnvVar disable_multi("LOOM_DISABLE_MULTI_DRAW_INDIRECT", "1");
    ScopedEnvVar disable_first(
        "LOOM_DISABLE_DRAW_INDIRECT_FIRST_INSTANCE", "1");

    auto renderer_result =
        loom::Renderer::createHeadless(64, 64, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::createHeadless failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);
    const loom::DeviceCapabilities& capabilities = renderer.capabilities();
    EXPECT_FALSE(capabilities.descriptor_indexing);
    EXPECT_FALSE(capabilities.runtime_descriptor_array);
    EXPECT_FALSE(capabilities.push_descriptor);
    EXPECT_FALSE(capabilities.multi_draw_indirect);
    EXPECT_FALSE(capabilities.draw_indirect_first_instance);

    auto push_material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .push_descriptors = true,
    });
    EXPECT_FALSE(push_material);
}
TEST(Renderer, UpdatesMaterialElementSamplersAtRuntime) {
    auto renderer_result =
        loom::Renderer::createHeadless(64, 64, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::createHeadless failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    std::vector<std::byte> pixels(4);
    auto first = renderer.createTexture(
        loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                          .width = 1,
                          .height = 1},
        std::span<const std::byte>(pixels));
    auto second = renderer.createTexture(
        loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                          .width = 1,
                          .height = 1},
        std::span<const std::byte>(pixels));
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("triangle.frag.spv"),
        .image_views = {{.binding = 0,
                         .descriptor_count = 2,
                         .sampler = {},
                         .element_samplers = {
                             loom::SamplerDesc{},
                             loom::SamplerDesc{}}}},
    });
    ASSERT_TRUE(material);
    const loom::TextureHandle textures[2] = {first->view(), second->view()};
    ASSERT_TRUE(material->get()->setTextures(
        0, std::span<const loom::TextureHandle>(textures)));
    EXPECT_EQ(material->get()->samplerCapacity(0), 2u);

    const loom::SamplerDesc replacements[2] = {
        loom::SamplerDesc{.mag_filter = loom::FilterMode::Nearest,
                          .min_filter = loom::FilterMode::Nearest},
        loom::SamplerDesc{.mag_filter = loom::FilterMode::Linear,
                          .min_filter = loom::FilterMode::Linear},
    };
    EXPECT_TRUE(renderer.updateMaterialSamplers(
        material->view(), 0,
        std::span<const loom::SamplerDesc>(replacements)));
    EXPECT_FALSE(renderer.updateMaterialSamplers(
        material->view(), 7,
        std::span<const loom::SamplerDesc>(replacements)));
}

TEST(Renderer, SetAllocatorPolicyWithLiveAllocations) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer allocator swap",
        .width = 320,
        .height = 240,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    EXPECT_GT(loom::detail::rendererPolicyAllocationCount(renderer), 0u);
    auto replaced =
        renderer.setAllocatorPolicy(loom::createVmaAllocatorPolicy());
    EXPECT_TRUE(replaced);
    EXPECT_TRUE(loom::detail::rendererGpuAllocatorActive(renderer));

    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);
    renderer.beginFrame();
    renderer.endFrame();
}

TEST(Renderer, SharedMaterialWrapsUniformSlicesAfter1024Binds) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer uniform wrap",
        .width = 320,
        .height = 240,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    constexpr uint32_t kCount = 1025;
    auto output_result = renderer.createBuffer(loom::BufferDesc{
        .size_bytes = kCount * sizeof(uint32_t),
        .usage_flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
    });
    ASSERT_TRUE(output_result);
    auto output = std::move(output_result);

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .compute_shader = testShader("uniform_value.comp.spv"),
        .uniform_buffers = {{0, static_cast<uint32_t>(sizeof(uint32_t))}},
        .storage_buffers = {{1}},
        .push_constants = {{0, static_cast<uint32_t>(sizeof(uint32_t))}},
    });
    ASSERT_TRUE(material_result);
    auto material = std::move(material_result);
    ASSERT_TRUE(material->get()->setStorage(1, output->view()));

    auto commands = renderer.createRecordedCommands();
    ASSERT_TRUE(commands);
    ASSERT_TRUE(renderer.recordCommands(
        commands->view(),
        [&](loom::CommandBuffer& command_buffer,
            const loom::FrameParams&) {
            for (uint32_t index = 0; index < kCount; ++index) {
                const uint32_t value =
                    index + 1 == kCount ? 0xDEADBEEFu : index + 1;
                ASSERT_TRUE(material->get()->setUniform(
                    0, std::as_bytes(std::span<const uint32_t>(&value, 1))));
                ASSERT_TRUE(material->get()->setPushConstants(
                    std::as_bytes(std::span<const uint32_t>(&index, 1))));
                computeOf(command_buffer).bindComputeMaterial(
                    material->view());
                computeOf(command_buffer).dispatch(1, 1, 1);
            }
        }));

    renderer.graph().clear();
    renderer.graph().addPass("secondary", [&](loom::PassBuilder& builder) {
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                secondaryOf(command_buffer).executeCommands(commands->view());
            });
    });
    renderer.graph().addPass("present", [](loom::PassBuilder& builder) {
        builder.writeSwapchain();
    });

    renderer.beginFrame();
    renderer.endFrame();
    loom::detail::rendererWaitIdle(renderer);

    const auto* values =
        static_cast<const uint32_t*>((*output)->mappedData());
    ASSERT_NE(values, nullptr);
    EXPECT_EQ(values[0], 0xDEADBEEFu);
    EXPECT_EQ(values[1], 2u);
    EXPECT_EQ(values[1023], 1024u);
    EXPECT_EQ(values[1024], 0xDEADBEEFu);
}

TEST(Renderer, RuntimeArrayTexturesRenderFallbackWithoutDescriptorIndexing) {
    ScopedEnvVar disable_indexing("LOOM_DISABLE_DESCRIPTOR_INDEXING", "1");
    ScopedEnvVar disable_push("LOOM_DISABLE_PUSH_DESCRIPTOR", "1");

    auto renderer_result =
        loom::Renderer::createHeadless(8, 8, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::createHeadless failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);
    ASSERT_FALSE(renderer.capabilities().runtime_descriptor_array);

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("texture_array_sample.frag.spv"),
        .image_views = {{.binding = 0,
                         .descriptor_count = 2,
                         .runtime_array = true,
                         .max_descriptors = 4}},
        .depth_test = false,
        .depth_write = false,
        .cull_mode = loom::CullMode::None,
    });
    ASSERT_TRUE(material);
    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);

    const auto make_texture = [&renderer](std::uint8_t red,
                                          std::uint8_t green) {
        const std::array<std::byte, 4> pixels{
            std::byte{red}, std::byte{green}, std::byte{0}, std::byte{255}};
        return renderer.createTexture(
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                              .width = 1,
                              .height = 1},
            std::span<const std::byte>(pixels));
    };
    auto red = make_texture(255, 0);
    auto green = make_texture(0, 255);
    ASSERT_TRUE(red);
    ASSERT_TRUE(green);

    const loom::TextureHandle textures[2] = {red->view(), green->view()};
    ASSERT_TRUE(material->get()->setTextures(
        0, std::span<const loom::TextureHandle>(textures)));
    const loom::TextureHandle three[3] = {red->view(), green->view(),
                                          red->view()};
    EXPECT_FALSE(material->get()->setTextures(
        0, std::span<const loom::TextureHandle>(three)));

    loom::TextureHandle target;
    renderer.graph().clear();
    renderer.graph().addPass("draw", [&](loom::PassBuilder& builder) {
        target = builder.createTexture(
            "target",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                              .width = 8,
                              .height = 8});
        builder.write(loom::ResourceHandle{target});
        builder.setCallback([&](loom::CommandBuffer& command_buffer,
                                const loom::FrameParams&) {
            const loom::Mesh& draw_mesh = *mesh->get();
            command_buffer.bindVertexBuffer(0, draw_mesh.vertexBuffer());
            command_buffer.bindMaterial(material->view(),
                                        draw_mesh.vertexLayout());
            command_buffer.draw(
                static_cast<uint32_t>(draw_mesh.vertexCount()));
        });
    });

    renderer.beginFrame();
    renderer.endFrame();
    loom::detail::rendererWaitIdle(renderer);

    auto readback = renderer.readTexture(target);
    ASSERT_TRUE(readback);
    const std::size_t center = (4u * 8u + 4u) * 4u;
    ASSERT_GT(readback->size(), center + 2);
    EXPECT_GT(std::to_integer<int>((*readback)[center]), 150);
    EXPECT_GT(std::to_integer<int>((*readback)[center + 1]), 150);
}

TEST(Renderer, ConcurrentBindAndUpdateMaterialSamplers) {
    auto renderer_result =
        loom::Renderer::createHeadless(64, 64, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::createHeadless failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    std::vector<std::byte> pixels(4);
    auto first = renderer.createTexture(
        loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                          .width = 1,
                          .height = 1},
        std::span<const std::byte>(pixels));
    auto second = renderer.createTexture(
        loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                          .width = 1,
                          .height = 1},
        std::span<const std::byte>(pixels));
    ASSERT_TRUE(first);
    ASSERT_TRUE(second);

    auto output = renderer.createBuffer(loom::BufferDesc{
        .size_bytes = sizeof(uint32_t),
        .usage_flags = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
    });
    ASSERT_TRUE(output);

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .compute_shader = testShader("write_value.comp.spv"),
        .storage_buffers = {{0}},
        .image_views = {{.binding = 2,
                         .descriptor_count = 2,
                         .element_samplers = {loom::SamplerDesc{},
                                              loom::SamplerDesc{}}}},
        .push_constants = {{0, static_cast<uint32_t>(sizeof(uint32_t))}},
    });
    ASSERT_TRUE(material);
    ASSERT_TRUE(material->get()->setStorage(0, output->view()));
    const loom::TextureHandle textures[2] = {first->view(), second->view()};
    ASSERT_TRUE(material->get()->setTextures(
        2, std::span<const loom::TextureHandle>(textures)));

    constexpr int kThreads = 4;
    constexpr int kIterations = 60;
    std::vector<loom::RecordedCommandsOwner> commands;
    commands.reserve(kThreads);
    for (int index = 0; index < kThreads; ++index) {
        auto created = renderer.createRecordedCommands();
        ASSERT_TRUE(created);
        commands.push_back(std::move(*created));
    }

    std::atomic<int> failures{0};
    std::vector<std::thread> threads;
    threads.reserve(kThreads);
    for (int index = 0; index < kThreads; ++index) {
        threads.emplace_back([&, index] {
            for (int iteration = 0; iteration < kIterations; ++iteration) {
                auto recorded = renderer.recordCommands(
                    commands[static_cast<std::size_t>(index)].view(),
                    [&](loom::CommandBuffer& command_buffer,
                        const loom::FrameParams&) {
                        computeOf(command_buffer).bindComputeMaterial(
                            material->view());
                    });
                if (!recorded) {
                    ++failures;
                }
            }
        });
    }

    const loom::SamplerDesc replacements[2] = {
        loom::SamplerDesc{.mag_filter = loom::FilterMode::Nearest,
                          .min_filter = loom::FilterMode::Nearest},
        loom::SamplerDesc{.mag_filter = loom::FilterMode::Linear,
                          .min_filter = loom::FilterMode::Linear},
    };
    for (int iteration = 0; iteration < kIterations; ++iteration) {
        auto updated = renderer.updateMaterialSamplers(
            material->view(), 2,
            std::span<const loom::SamplerDesc>(replacements));
        if (!updated) {
            ++failures;
        }
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
    EXPECT_EQ(failures.load(), 0);
}

TEST(Renderer, FinalizeFrameDropsExpiredGpuRegistrations) {
    auto renderer_result =
        loom::Renderer::createHeadless(16, 16, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::createHeadless failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);
    EXPECT_EQ(loom::detail::rendererGpuResourceRegistrationCount(renderer), 0u);

    {
        auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
        auto material = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = testShader("triangle.vert.spv"),
            .fragment_shader = testShader("triangle.frag.spv"),
        });
        ASSERT_TRUE(mesh);
        ASSERT_TRUE(material);
        EXPECT_EQ(loom::detail::rendererGpuResourceRegistrationCount(renderer),
                  2u);
        renderer.beginFrame();
        renderer.endFrame();
        EXPECT_EQ(loom::detail::rendererGpuResourceRegistrationCount(renderer),
                  2u);
    }

    for (int frame = 0; frame < 4; ++frame) {
        renderer.beginFrame();
        renderer.endFrame();
    }
    loom::detail::rendererWaitIdle(renderer);
    EXPECT_EQ(loom::detail::rendererGpuResourceRegistrationCount(renderer), 0u);
}

TEST(Renderer, TextureLayoutRestoredAfterReadbackAndReuse) {
    auto renderer_result =
        loom::Renderer::createHeadless(8, 8, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::createHeadless failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    const auto layout = [](loom::TextureHandle texture) {
        return static_cast<VkImageLayout>(texture.get()->imageLayout());
    };

    const std::array<std::byte, 16> pixels{
        std::byte{0}, std::byte{255}, std::byte{0}, std::byte{255},
        std::byte{0}, std::byte{255}, std::byte{0}, std::byte{255},
        std::byte{0}, std::byte{255}, std::byte{0}, std::byte{255},
        std::byte{0}, std::byte{255}, std::byte{0}, std::byte{255}};
    auto uploaded = renderer.createTexture(
        loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                          .width = 2,
                          .height = 2},
        std::span<const std::byte>(pixels));
    ASSERT_TRUE(uploaded);
    EXPECT_EQ(layout(uploaded->view()),
              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    auto copied = renderer.copyTexture(uploaded->view());
    ASSERT_TRUE(copied);
    EXPECT_EQ(layout(copied->view()),
              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    loom::TextureHandle color;
    renderer.graph().clear();
    renderer.graph().addPass("write", [&](loom::PassBuilder& builder) {
        color = builder.createTexture(
            "color",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                              .width = 8,
                              .height = 8});
        builder.write(loom::ResourceHandle{color});
        builder.setLoadOp(loom::LoadOp::Load, loom::LoadOp::Load);
    });
    renderer.beginFrame();
    renderer.endFrame();
    loom::detail::rendererWaitIdle(renderer);
    EXPECT_EQ(layout(color), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

    auto first_readback = renderer.readTexture(color);
    ASSERT_TRUE(first_readback);
    EXPECT_EQ(layout(color), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    ASSERT_TRUE(renderer.clearTexture(color, glm::vec4(0.0f, 1.0f, 0.0f, 1.0f)));
    EXPECT_EQ(layout(color), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("storage_sample.frag.spv"),
        .image_views = {{0}},
        .depth_test = false,
        .depth_write = false,
        .cull_mode = loom::CullMode::None,
    });
    ASSERT_TRUE(material);
    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);

    loom::TextureHandle sampled;
    renderer.graph().addPass("sample", [&](loom::PassBuilder& builder) {
        sampled = builder.createTexture(
            "sampled",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                              .width = 8,
                              .height = 8});
        builder.read(loom::ResourceHandle{color});
        builder.write(loom::ResourceHandle{sampled});
        builder.setCallback([&](loom::CommandBuffer& command_buffer,
                                const loom::FrameParams&) {
            material->get()->setTexture(0, color);
            const loom::Mesh& draw_mesh = *mesh->get();
            command_buffer.bindVertexBuffer(0, draw_mesh.vertexBuffer());
            command_buffer.bindMaterial(material->view(),
                                        draw_mesh.vertexLayout());
            command_buffer.draw(
                static_cast<uint32_t>(draw_mesh.vertexCount()));
        });
    });

    loom::detail::resetValidationIssueCount();
    renderer.beginFrame();
    renderer.endFrame();
    loom::detail::rendererWaitIdle(renderer);
    EXPECT_EQ(loom::detail::validationIssueCount(), 0u);

    auto sampled_readback = renderer.readTexture(sampled);
    ASSERT_TRUE(sampled_readback);
    const std::size_t center = (4u * 8u + 4u) * 4u;
    ASSERT_GT(sampled_readback->size(), center + 1);
    EXPECT_GT(std::to_integer<int>((*sampled_readback)[center + 1]), 150);
}

TEST(Renderer, CompileFailureSkipsPresentAndRecovers) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer failed frame",
        .width = 320,
        .height = 240,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    renderer.graph().clear();
    renderer.graph().addPass("invalid", [](loom::PassBuilder&) {});
    const uint64_t before = loom::detail::rendererPresentCount(renderer);
    renderer.beginFrame();
    renderer.endFrame();
    EXPECT_FALSE(renderer.graph().lastError().empty());
    EXPECT_EQ(loom::detail::rendererPresentCount(renderer), before);

    renderer.graph().clear();
    renderer.graph().addPass("present", [](loom::PassBuilder& builder) {
        builder.writeSwapchain();
    });
    renderer.beginFrame();
    renderer.endFrame();
    EXPECT_GT(loom::detail::rendererPresentCount(renderer), before);
}

TEST(Renderer, RecoversFromInjectedFrameFailures) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "renderer injected failures",
        .width = 320,
        .height = 240,
        .resizable = true,
    });
    auto renderer_result = tryRenderer(window, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::create failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    {
        ScopedEnvVar fail_acquire("LOOM_TEST_FAIL_ACQUIRE", "1");
        EXPECT_FALSE(renderer.beginFrame().isValid());
    }
    {
        ScopedEnvVar fail_submit("LOOM_TEST_FAIL_SUBMIT", "1");
        EXPECT_TRUE(renderer.beginFrame().isValid());
        renderer.endFrame();
    }
    {
        ScopedEnvVar fail_present("LOOM_TEST_FAIL_PRESENT", "1");
        EXPECT_TRUE(renderer.beginFrame().isValid());
        renderer.endFrame();
    }

    for (int frame = 0; frame < 3; ++frame) {
        loom::FrameContext context = renderer.beginFrame();
        ASSERT_TRUE(context.isValid());
        renderer.endFrame();
    }

    {
        ScopedEnvVar fail_swapchain("LOOM_TEST_FAIL_SWAPCHAIN", "1");
        ASSERT_TRUE(renderer.setPresentPolicy(
            loom::createUnlimitedPresentPolicy()));
        EXPECT_FALSE(renderer.beginFrame().isValid());
    }
    loom::FrameContext recovered = renderer.beginFrame();
    ASSERT_TRUE(recovered.isValid());
    renderer.endFrame();
}

TEST(Renderer, ExternalTextureCanBeImportedIntoGraph) {
    auto renderer_result =
        loom::Renderer::createHeadless(8, 8, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::createHeadless failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    const std::array<std::byte, 4> pixels{
        std::byte{255}, std::byte{0}, std::byte{0}, std::byte{255}};
    auto external = renderer.createTexture(
        loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                          .width = 1,
                          .height = 1},
        std::span<const std::byte>(pixels));
    ASSERT_TRUE(external);

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("storage_sample.frag.spv"),
        .image_views = {{0}},
        .depth_test = false,
        .depth_write = false,
        .cull_mode = loom::CullMode::None,
    });
    ASSERT_TRUE(material);
    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);

    loom::TextureHandle target;
    loom::TextureHandle imported;
    renderer.graph().clear();
    renderer.graph().addPass("import", [&](loom::PassBuilder& builder) {
        imported = builder.importTexture("external", external->view());
        target = builder.createTexture(
            "target",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                              .width = 8,
                              .height = 8});
        builder.read(loom::ResourceHandle{imported});
        builder.write(loom::ResourceHandle{target});
        builder.setCallback([&](loom::CommandBuffer& command_buffer,
                                const loom::FrameParams&) {
            material->get()->setTexture(0, imported);
            const loom::Mesh& draw_mesh = *mesh->get();
            command_buffer.bindVertexBuffer(0, draw_mesh.vertexBuffer());
            command_buffer.bindMaterial(material->view(),
                                        draw_mesh.vertexLayout());
            command_buffer.draw(
                static_cast<uint32_t>(draw_mesh.vertexCount()));
        });
    });

    ASSERT_TRUE(renderer.graph().compile()) << renderer.graph().lastError();
    renderer.beginFrame();
    renderer.endFrame();
    loom::detail::rendererWaitIdle(renderer);

    auto readback = renderer.readTexture(target);
    ASSERT_TRUE(readback);
    const std::size_t center = (4u * 8u + 4u) * 4u;
    ASSERT_GT(readback->size(), center);
    EXPECT_GT(std::to_integer<int>((*readback)[center]), 150);
}

TEST(Renderer, SinglePassWritesAllColorAttachments) {
    auto renderer_result =
        loom::Renderer::createHeadless(8, 8, loom::Profile::Simple());
    if (!renderer_result) {
        GTEST_SKIP() << "Renderer::createHeadless failed: "
                     << renderer_result.error().message;
    }
    loom::Renderer renderer = std::move(*renderer_result);

    auto material = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = testShader("triangle.vert.spv"),
        .fragment_shader = testShader("mrt.frag.spv"),
        .depth_test = false,
        .depth_write = false,
        .cull_mode = loom::CullMode::None,
    });
    ASSERT_TRUE(material);
    auto mesh = renderer.createMesh(loom::builtin::meshes::triangle());
    ASSERT_TRUE(mesh);

    loom::TextureHandle first;
    loom::TextureHandle second;
    renderer.graph().clear();
    renderer.graph().addPass("mrt", [&](loom::PassBuilder& builder) {
        first = builder.createTexture(
            "first",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                              .width = 8,
                              .height = 8});
        second = builder.createTexture(
            "second",
            loom::TextureDesc{.format = loom::TextureFormat::RGBA8_UNORM,
                              .width = 8,
                              .height = 8});
        builder.write(loom::ResourceHandle{first});
        builder.write(loom::ResourceHandle{second});
        builder.setCallback([&](loom::CommandBuffer& command_buffer,
                                const loom::FrameParams&) {
            const loom::Mesh& draw_mesh = *mesh->get();
            command_buffer.bindVertexBuffer(0, draw_mesh.vertexBuffer());
            command_buffer.bindMaterial(material->view(),
                                        draw_mesh.vertexLayout());
            command_buffer.draw(
                static_cast<uint32_t>(draw_mesh.vertexCount()));
        });
    });

    ASSERT_TRUE(renderer.graph().compile()) << renderer.graph().lastError();
    renderer.beginFrame();
    renderer.endFrame();
    loom::detail::rendererWaitIdle(renderer);

    auto first_readback = renderer.readTexture(first);
    auto second_readback = renderer.readTexture(second);
    ASSERT_TRUE(first_readback);
    ASSERT_TRUE(second_readback);
    const std::size_t center = (4u * 8u + 4u) * 4u;
    ASSERT_GT(first_readback->size(), center + 2);
    ASSERT_GT(second_readback->size(), center + 2);
    EXPECT_GT(std::to_integer<int>((*first_readback)[center]), 150);
    EXPECT_GT(std::to_integer<int>((*second_readback)[center + 2]), 150);
}
