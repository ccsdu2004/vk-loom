#include <loom/Loom.h>
#include <loom_ext/geometry/Primitives.h>

#include <CLI/CLI.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>
#include <string>
#include <utility>

#ifndef LOOM_TRIANGLE_PIPELINE_SHADER_DIR
#define LOOM_TRIANGLE_PIPELINE_SHADER_DIR "shaders"
#endif

namespace {

enum class Mode {
    Rotate,
    Geometry,
    Tessellation,
};

const char* modeName(Mode mode) {
    switch (mode) {
        case Mode::Rotate:
            return "rotate";
        case Mode::Geometry:
            return "geometry";
        case Mode::Tessellation:
            return "tessellation";
    }
    return "rotate";
}

bool parseMode(const std::string& value, Mode& mode) {
    if (value == "rotate") {
        mode = Mode::Rotate;
        return true;
    }
    if (value == "geometry") {
        mode = Mode::Geometry;
        return true;
    }
    if (value == "tessellation") {
        mode = Mode::Tessellation;
        return true;
    }
    return false;
}

std::string shader(const char* name) {
    return std::string(LOOM_TRIANGLE_PIPELINE_SHADER_DIR) + "/" + name;
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    std::string initial_mode = "rotate";
    CLI::App app{"Loom triangle pipeline sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    app.add_option("--mode", initial_mode,
                   "Initial mode: rotate, geometry, tessellation");
    CLI11_PARSE(app, argc, argv);

    Mode mode = Mode::Rotate;
    if (!parseMode(initial_mode, mode)) {
        std::fprintf(stderr, "unknown mode '%s'; using rotate\n",
                     initial_mode.c_str());
        mode = Mode::Rotate;
    }

    auto window_result = loom::Window::create(loom::WindowDesc{
        .title = "Loom: Triangle Pipeline",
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

    auto mesh_result = renderer.createMesh(*loom::geometry::makeTriangle(loom::geometry::TriangleOptions{}));
    if (!mesh_result) {
        std::fprintf(stderr, "createMesh failed: %s\n",
                     mesh_result.error().message.c_str());
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    const auto make_material = [&](const std::string& vertex,
                                   const std::string& fragment,
                                   const std::string& geometry,
                                   const std::string& tess_control,
                                   const std::string& tess_eval,
                                   uint32_t patch_control_points) {
        loom::MaterialDesc desc;
        desc.vertex_shader = shader(vertex.c_str());
        desc.fragment_shader = shader(fragment.c_str());
        if (!geometry.empty()) {
            desc.geometry_shader = shader(geometry.c_str());
        }
        if (!tess_control.empty()) {
            desc.tessellation_control_shader = shader(tess_control.c_str());
            desc.tessellation_evaluation_shader = shader(tess_eval.c_str());
            desc.patch_control_points = patch_control_points;
        }
        desc.uniform_buffers = {
            {1, static_cast<uint32_t>(sizeof(glm::mat4))}};
        desc.cull_mode = loom::CullMode::None;
        return renderer.createMaterial(std::move(desc));
    };

    loom::MaterialOwner rotate_material;
    loom::MaterialOwner geometry_material;
    loom::MaterialOwner tessellation_material;

    auto rotate_result =
        make_material("rotating.vert.spv", "rotating.frag.spv", "", "", "", 0);
    if (rotate_result) {
        rotate_material = std::move(*rotate_result);
    } else {
        std::fprintf(stderr, "createMaterial (rotate) failed: %s\n",
                     rotate_result.error().message.c_str());
        return 1;
    }

    auto geometry_result = make_material(
        "geom.vert.spv", "geom.frag.spv", "geom.geom.spv", "", "", 0);
    if (geometry_result) {
        geometry_material = std::move(*geometry_result);
    } else {
        std::fprintf(stderr,
                     "geometry shader unavailable: %s\n",
                     geometry_result.error().message.c_str());
    }

    auto tessellation_result =
        make_material("tess.vert.spv", "tess.frag.spv", "", "tess.tesc.spv",
                      "tess.tese.spv", 3);
    if (tessellation_result) {
        tessellation_material = std::move(*tessellation_result);
    } else {
        std::fprintf(stderr,
                     "tessellation shader unavailable: %s\n",
                     tessellation_result.error().message.c_str());
    }

    const auto materialFor = [&](Mode candidate) -> loom::MaterialHandle {
        switch (candidate) {
            case Mode::Rotate:
                return rotate_material.view();
            case Mode::Geometry:
                return geometry_material ? geometry_material.view()
                                         : rotate_material.view();
            case Mode::Tessellation:
                return tessellation_material ? tessellation_material.view()
                                             : rotate_material.view();
        }
        return rotate_material.view();
    };

    const auto selectMode = [&](Mode candidate) {
        if (candidate == Mode::Geometry && !geometry_material) {
            std::fprintf(stderr,
                         "geometry mode unavailable on this device\n");
            return;
        }
        if (candidate == Mode::Tessellation && !tessellation_material) {
            std::fprintf(stderr,
                         "tessellation mode unavailable on this device\n");
            return;
        }
        mode = candidate;
        std::printf("mode: %s\n", modeName(mode));
    };

    std::printf("mode: %s (1=rotate, 2=geometry, 3=tessellation)\n",
                modeName(mode));

    int rendered = 0;
    while (window.isOpen() && (frames == 0 || rendered < frames)) {
        window.pollEvents();
        if (window.keyState(loom::Key::Num1).pressed) {
            selectMode(Mode::Rotate);
        }
        if (window.keyState(loom::Key::Num2).pressed) {
            selectMode(Mode::Geometry);
        }
        if (window.keyState(loom::Key::Num3).pressed) {
            selectMode(Mode::Tessellation);
        }

        const loom::FrameContext context = renderer.beginFrame();
        const float speed = mode == Mode::Geometry ? 0.7f : 1.0f;
        const glm::mat4 world = glm::rotate(
            glm::mat4(1.0f), context.frameParams().time_seconds * speed,
            glm::vec3(0.0f, 0.0f, 1.0f));
        renderer.draw(mesh, materialFor(mode), world);

        renderer.endFrame();
        ++rendered;
    }

    return 0;
}
