#pragma once

#include <gtest/gtest.h>

#include <loom/Loom.h>
#include <loom/builtin/Meshes.h>
#include <loom/policy/SubmitPolicy.h>

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <utility>

namespace {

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
        .vertex_shader = "triangle.vert",
        .fragment_shader = "triangle.frag",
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
        .vertex_shader = "triangle.vert",
        .fragment_shader = "triangle.frag",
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
