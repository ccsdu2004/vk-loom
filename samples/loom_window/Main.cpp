#include <loom/Window.h>

#include <CLI/CLI.hpp>

#include <cstdio>
#include <utility>

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom loom_window sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    auto result = loom::Window::create(loom::WindowDesc{
        .title = "Loom window",
        .width = 1280,
        .height = 720,
        .resizable = true,
    });
    if (!result) {
        std::fprintf(stderr, "Window::create failed: %s\n", result.error().message.c_str());
        return 1;
    }

    auto window = std::move(*result);
    std::printf("loom::Window created (framebuffer %ux%u).\n", window.width(), window.height());

    int polls = 0;
    while (window.isOpen() && (frames == 0 || polls < frames)) {
        window.pollEvents();
        ++polls;
    }

    return 0;
}
