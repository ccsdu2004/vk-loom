#include <loom/Loom.h>
#include <loom_ext/effex/Effects.h>
#include <loom_ext/geometry/Primitives.h>

#include <CLI/CLI.hpp>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <utility>

#ifndef LOOM_TAA_SHADER_DIR
#define LOOM_TAA_SHADER_DIR "shaders"
#endif

namespace {

float halton(uint32_t index, uint32_t base) {
    float result = 0.0f;
    float fraction = 1.0f;
    while (index > 0) {
        fraction /= static_cast<float>(base);
        result += fraction * static_cast<float>(index % base);
        index /= base;
    }
    return result;
}

template <typename T>
bool setUniform(loom::MaterialOwner& material, std::uint32_t binding,
                const T& value) {
    return static_cast<bool>(material.get()->setUniform(
        binding, std::as_bytes(std::span<const T>(&value, 1))));
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom taa_demo: temporal anti-aliasing"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: TAA",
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

    auto cube_result = renderer.createMesh(*loom::geometry::makeCube(
        loom::geometry::CubeOptions{.with_texcoords = false}));
    if (!cube_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     cube_result.error().message.c_str());
        return 1;
    }
    auto cube = std::move(*cube_result);

    auto fullscreen_result = loom::effex::createFullscreenMesh(renderer);
    if (!fullscreen_result) {
        std::fprintf(stderr, "createFullscreenMesh failed: %s\n",
                     fullscreen_result.error().message.c_str());
        return 1;
    }
    auto fullscreen = std::move(*fullscreen_result);

    loom::SamplerDesc depth_sampler;
    depth_sampler.min_filter = loom::FilterMode::Nearest;
    depth_sampler.mag_filter = loom::FilterMode::Nearest;
    depth_sampler.mipmap_mode = loom::MipmapMode::Nearest;
    depth_sampler.address_u = loom::AddressMode::ClampToEdge;
    depth_sampler.address_v = loom::AddressMode::ClampToEdge;

    const std::string shader_dir = LOOM_TAA_SHADER_DIR;
    auto scene_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = shader_dir + "/scene.vert.spv",
        .fragment_shader = shader_dir + "/scene.frag.spv",
        .uniform_buffers = {
            {1, static_cast<std::uint32_t>(sizeof(glm::mat4))},
            {2, static_cast<std::uint32_t>(sizeof(glm::mat4))},
            {3, static_cast<std::uint32_t>(sizeof(glm::vec4))}},
        .requires_depth = true,
        .cull_mode = loom::CullMode::Back,
    });
    if (!scene_material_result) {
        std::fprintf(stderr, "createMaterial (scene) failed: %s\n",
                     scene_material_result.error().message.c_str());
        return 1;
    }
    auto scene_material = std::move(*scene_material_result);

    auto taa_material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader = shader_dir + "/fullscreen.vert.spv",
        .fragment_shader = shader_dir + "/taa_resolve.frag.spv",
        .uniform_buffers = {
            {3, static_cast<std::uint32_t>(sizeof(glm::vec4))},
            {4, static_cast<std::uint32_t>(sizeof(glm::mat4))},
            {5, static_cast<std::uint32_t>(sizeof(glm::mat4))}},
        .image_views = {
            {0},
            {1},
            loom::ImageViewDesc{2, 1, depth_sampler}},
        .cull_mode = loom::CullMode::None,
    });
    if (!taa_material_result) {
        std::fprintf(stderr, "createMaterial (taa) failed: %s\n",
                     taa_material_result.error().message.c_str());
        return 1;
    }
    auto taa_material = std::move(*taa_material_result);

    const auto make_copy_material = [&](loom::MaterialOwner& out) -> bool {
        auto created = renderer.createMaterial(loom::MaterialDesc{
            .vertex_shader = shader_dir + "/fullscreen.vert.spv",
            .fragment_shader = shader_dir + "/copy.frag.spv",
            .image_views = {{0}},
            .cull_mode = loom::CullMode::None,
        });
        if (!created) {
            return false;
        }
        out = std::move(*created);
        return true;
    };
    loom::MaterialOwner present_material;
    loom::MaterialOwner history_material;
    if (!make_copy_material(present_material) ||
        !make_copy_material(history_material)) {
        std::fprintf(stderr, "createMaterial (copy) failed\n");
        return 1;
    }

    loom::TextureHandle scene_color;
    loom::TextureHandle depth;
    loom::TextureHandle taa_output;
    loom::TextureHandle history;

    const auto draw_mesh = [&](loom::CommandBuffer& command_buffer,
                               loom::MeshHandle mesh_handle,
                               loom::MaterialHandle material) {
        const loom::Mesh& mesh = *mesh_handle.get();
        command_buffer.bindVertexBuffer(0, mesh.vertexBuffer());
        command_buffer.bindIndexBuffer(mesh.indexBuffer());
        command_buffer.bindMaterial(material, mesh.vertexLayout());
        command_buffer.drawIndexed(
            static_cast<std::uint32_t>(mesh.indexCount()));
    };

    renderer.graph().clear();
    renderer.graph().addPass("scene", [&](loom::PassBuilder& builder) {
        loom::TextureDesc color_desc;
        color_desc.format = loom::TextureFormat::RGBA16_FLOAT;
        scene_color = builder.createTexture("scene_color", color_desc);
        depth = builder.createDepth("depth", loom::DepthDesc{});
        history = builder.createTexture("history", color_desc);
        builder.write(loom::ResourceHandle{scene_color});
        builder.write(loom::ResourceHandle{depth});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                draw_mesh(command_buffer, cube.view(), scene_material.view());
            });
    });
    renderer.graph().addPass("taa", [&](loom::PassBuilder& builder) {
        loom::TextureDesc output_desc;
        output_desc.format = loom::TextureFormat::RGBA16_FLOAT;
        taa_output = builder.createTexture("taa_output", output_desc);
        builder.read(loom::ResourceHandle{scene_color});
        builder.readCrossFrame(loom::ResourceHandle{history});
        builder.read(loom::ResourceHandle{depth});
        builder.write(loom::ResourceHandle{taa_output});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                draw_mesh(command_buffer, fullscreen.view(),
                          taa_material.view());
            });
    });
    renderer.graph().addPass("present", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{taa_output});
        builder.writeSwapchain();
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                draw_mesh(command_buffer, fullscreen.view(),
                          present_material.view());
            });
    });
    renderer.graph().addPass("history", [&](loom::PassBuilder& builder) {
        builder.read(loom::ResourceHandle{taa_output});
        builder.write(loom::ResourceHandle{history});
        builder.setCallback(
            [&](loom::CommandBuffer& command_buffer,
                const loom::FrameParams&) {
                draw_mesh(command_buffer, fullscreen.view(),
                          history_material.view());
            });
    });

    if (!scene_color || !depth || !taa_output || !history) {
        std::fprintf(stderr, "graph resource creation failed\n");
        return 1;
    }

    (void)taa_material.get()->setTexture(0, scene_color);
    (void)taa_material.get()->setTexture(1, history);
    (void)taa_material.get()->setTexture(2, depth);
    (void)present_material.get()->setTexture(0, taa_output);
    (void)history_material.get()->setTexture(0, taa_output);

    loom::Camera camera;
    renderer.setCamera(&camera);

    glm::mat4 prev_view_projection(1.0f);
    std::uint32_t frame_index = 0;

    int rendered = 0;
    while (window.isOpen() && (frames == 0 || rendered < frames)) {
        window.pollEvents();
        const loom::FrameContext context = renderer.beginFrame();

        const float time = context.frameParams().time_seconds;
        const float aspect =
            static_cast<float>(window.width()) /
            static_cast<float>(window.height());
        camera.setPerspective(50.0f, aspect, 0.1f, 100.0f);
        const float angle = time * 0.5f;
        camera.lookAt(glm::vec3(std::sin(angle) * 5.0f, 2.0f,
                                std::cos(angle) * 5.0f),
                      glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));

        const glm::mat4 view_projection = camera.viewProjection();
        const glm::mat4 inv_view_projection = glm::inverse(view_projection);

        const std::uint32_t halton_index = (frame_index % 16) + 1;
        const float jitter_x =
            (halton(halton_index, 2) - 0.5f) * 2.0f /
            static_cast<float>(window.width());
        const float jitter_y =
            (halton(halton_index, 3) - 0.5f) * 2.0f /
            static_cast<float>(window.height());

        const glm::mat4 world(1.0f);
        (void)setUniform(scene_material, 1, world);
        (void)setUniform(scene_material, 2, view_projection);
        (void)setUniform(scene_material, 3,
                         glm::vec4(jitter_x, jitter_y, 0.0f, 0.0f));

        const glm::vec4 params(0.9f, frame_index == 0 ? 1.0f : 0.0f, 0.0f,
                               0.0f);
        (void)setUniform(taa_material, 3, params);
        (void)setUniform(taa_material, 4, inv_view_projection);
        (void)setUniform(taa_material, 5, prev_view_projection);

        prev_view_projection = view_projection;
        ++frame_index;

        renderer.endFrame();
        ++rendered;
    }

    return 0;
}
