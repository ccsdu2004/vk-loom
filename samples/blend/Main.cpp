#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>
#include <loom/policy/SubmitPolicy.h>

#include <CLI/CLI.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>
#include <span>
#include <string>
#include <utility>

#ifndef LOOM_BLEND_SHADER_DIR
#define LOOM_BLEND_SHADER_DIR "shaders"
#endif

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom blend sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Alpha Blending",
        .width = 960,
        .height = 640,
        .resizable = true,
    });
    if (!window_result) {
        std::fprintf(stderr, "Window::create failed: %s\n",
                     window_result.error().message.c_str());
        return 1;
    }
    auto window = std::move(*window_result);

    auto renderer_result =
        loom::Renderer::create(window, loom::Profile::Simple());
    if (!renderer_result) {
        std::fprintf(stderr, "Renderer::create failed: %s\n",
                     renderer_result.error().message.c_str());
        return 1;
    }
    auto renderer = std::move(*renderer_result);

    auto policy = renderer.setSubmitPolicy(loom::createImmediateSubmitPolicy());
    if (!policy) {
        std::fprintf(stderr, "setSubmitPolicy failed: %s\n",
                     policy.error().message.c_str());
        return 1;
    }

    loom::Camera camera;
    camera.setPerspective(
        50.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 0.8f, 5.0f), glm::vec3(0.0f, 0.0f, 0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    auto mesh_result = renderer.createMesh(loom::geometry::cube());
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    const auto make_material = [&](glm::vec4 color, const char* name) {
        auto created = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader =
                std::string(LOOM_BLEND_SHADER_DIR) + "/blend.vert.spv",
            .fragment_shader =
                std::string(LOOM_BLEND_SHADER_DIR) + "/blend.frag.spv",
            .uniform_buffers = {{1,
                                 static_cast<uint32_t>(sizeof(glm::mat4))},
                                {2,
                                 static_cast<uint32_t>(sizeof(glm::mat4))},
                                {3, static_cast<uint32_t>(sizeof(glm::vec4))}},
            .requires_depth = true,
            .depth_write = false,
            .blend_mode = loom::BlendMode::AlphaBlend,
            .cull_mode = loom::CullMode::None,
        });
        if (!created) {
            std::fprintf(stderr, "createMaterial (%s) failed: %s\n", name,
                         created.error().message.c_str());
            return loom::MaterialOwner{};
        }
        const std::span<const glm::vec4> tint(&color, 1);
        (void)created->get()->setUniform(3, std::as_bytes(tint));
        return std::move(*created);
    };

    auto back_material = make_material(glm::vec4(0.9f, 0.3f, 0.2f, 0.45f),
                                       "back");
    auto front_material = make_material(glm::vec4(0.2f, 0.6f, 1.0f, 0.75f),
                                        "front");
    if (!back_material || !front_material) {
        return 1;
    }

    int rendered = 0;
    while (window.isOpen() && (frames == 0 || rendered < frames)) {
        window.pollEvents();
        const loom::FrameContext context = renderer.beginFrame();

        const glm::mat4 view_projection = camera.viewProjection();
        const std::span<const glm::mat4> view_projection_span(
            &view_projection, 1);
        (void)back_material.get()->setUniform(
            2, std::as_bytes(view_projection_span));
        (void)front_material.get()->setUniform(
            2, std::as_bytes(view_projection_span));

        const float time = context.frameParams().time_seconds;
        glm::mat4 back = glm::translate(glm::mat4(1.0f),
                                        glm::vec3(-0.8f, 0.0f, -1.2f));
        back = glm::rotate(back, time * 0.4f, glm::vec3(0.3f, 1.0f, 0.0f));
        back = glm::scale(back, glm::vec3(1.3f));

        glm::mat4 front = glm::translate(glm::mat4(1.0f),
                                         glm::vec3(0.8f, 0.0f, 0.6f));
        front = glm::rotate(front, -time * 0.5f,
                            glm::vec3(0.2f, 1.0f, 0.4f));
        front = glm::scale(front, glm::vec3(1.1f));

        renderer.draw(mesh, back_material, back);
        renderer.draw(mesh, front_material, front);
        renderer.endFrame();
        ++rendered;
    }

    return 0;
}
