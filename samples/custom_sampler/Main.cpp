#include <loom/Loom.h>
#include <loom/LoomImport.h>

#include <CLI/CLI.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <bit>
#include <cstdio>
#include <span>
#include <string>
#include <utility>

#ifndef LOOM_SAMPLER_SHADER_DIR
#define LOOM_SAMPLER_SHADER_DIR "shaders"
#endif

#ifndef LOOM_SAMPLER_ASSET_DIR
#define LOOM_SAMPLER_ASSET_DIR "assets"
#endif

int main(int argc, char** argv) {
    int frames = 0;
    std::string texture_path =
        std::string(LOOM_DATA_DIR) + "/images/kitten.png";
    CLI::App app{"Loom custom_sampler sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--texture", texture_path,
                   "Image file to sample (PNG/JPG/BMP/PPM)");
    CLI11_PARSE(app, argc, argv);

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Custom Sampler",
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

    auto imported = loom::importTexture(texture_path);
    if (!imported) {
        std::fprintf(stderr, "importTexture failed: %s\n",
                     imported.error().message.c_str());
        return 1;
    }

    loom::TextureDesc texture_desc = imported->desc;
    texture_desc.mip_levels = std::max(
        1u, static_cast<uint32_t>(std::bit_width(
                std::max(imported->desc.width, imported->desc.height))));
    auto texture_result = renderer.createTexture(
        texture_desc, std::span<const std::byte>(imported->pixels));
    if (!texture_result) {
        std::fprintf(stderr, "createTexture failed: %s\n",
                     texture_result.error().message.c_str());
        return 1;
    }
    auto texture = std::move(*texture_result);

    const glm::vec3 positions[4] = {
        {-0.85f, -0.85f, 0.0f},
        {0.85f, -0.85f, 0.0f},
        {0.85f, 0.85f, 0.0f},
        {-0.85f, 0.85f, 0.0f},
    };
    const glm::vec2 texcoords[4] = {
        {0.0f, 0.0f},
        {3.0f, 0.0f},
        {3.0f, 3.0f},
        {0.0f, 3.0f},
    };
    loom::MeshData quad = loom::mesh_data::fromPositionsTexcoords(
        std::span<const glm::vec3>(positions, 4),
        std::span<const glm::vec2>(texcoords, 4));
    quad.indices = {0, 1, 2, 0, 2, 3};
    if (!quad.validate()) {
        std::fprintf(stderr, "quad mesh validation failed\n");
        return 1;
    }

    auto mesh_result = renderer.createMesh(std::move(quad));
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    loom::SamplerDesc sampler;
    sampler.mag_filter = loom::FilterMode::Nearest;
    sampler.min_filter = loom::FilterMode::Nearest;
    sampler.mipmap_mode = loom::MipmapMode::Nearest;
    sampler.address_u = loom::AddressMode::ClampToEdge;
    sampler.address_v = loom::AddressMode::ClampToEdge;
    sampler.max_lod =
        static_cast<float>(std::max(1u, texture_desc.mip_levels) - 1);
    if (renderer.capabilities().sampler_anisotropy) {
        sampler.anisotropy_enable = true;
        sampler.max_anisotropy = 8;
    }

    auto material_result = renderer.createMaterial(loom::MaterialDesc{
        .vertex_shader =
            std::string(LOOM_SAMPLER_SHADER_DIR) + "/sampler.vert.spv",
        .fragment_shader =
            std::string(LOOM_SAMPLER_SHADER_DIR) + "/sampler.frag.spv",
        .uniform_buffers = {{1, static_cast<uint32_t>(sizeof(glm::mat4))},
                            {2, static_cast<uint32_t>(sizeof(glm::mat4))}},
        .image_views = {{0, 1, sampler}},
        .cull_mode = loom::CullMode::None,
    });
    if (!material_result) {
        std::fprintf(stderr, "createMaterial failed: %s\n",
                     material_result.error().message.c_str());
        return 1;
    }
    auto material = std::move(*material_result);

    auto bound = material.get()->setTexture(0, texture.view());
    if (!bound) {
        std::fprintf(stderr, "setTexture failed: %s\n",
                     bound.error().message.c_str());
        return 1;
    }

    loom::Camera camera;
    camera.setPerspective(
        50.0f, static_cast<float>(window.width()) / window.height(), 0.1f,
        100.0f);
    camera.lookAt(glm::vec3(0.0f, 0.0f, 3.0f), glm::vec3(0.0f),
                  glm::vec3(0.0f, 1.0f, 0.0f));
    renderer.setCamera(&camera);

    int rendered = 0;
    while (window.isOpen() && (frames == 0 || rendered < frames)) {
        window.pollEvents();
        const loom::FrameContext context = renderer.beginFrame();

        const glm::mat4 view_projection = camera.viewProjection();
        const std::span<const glm::mat4> view_projection_span(
            &view_projection, 1);
        (void)material.get()->setUniform(2,
                                         std::as_bytes(view_projection_span));

        const glm::mat4 world = glm::rotate(
            glm::mat4(1.0f),
            context.frameParams().time_seconds * 0.35f,
            glm::vec3(0.0f, 0.0f, 1.0f));
        renderer.draw(mesh, material, world);
        renderer.endFrame();
        ++rendered;
    }

    return 0;
}
