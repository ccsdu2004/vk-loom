#include <loom/window.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

int main(int argc, char** argv) {
    int frames = 0;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            frames = std::atoi(argv[++i]);
        }
    }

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
    while (window.is_open() && (frames == 0 || polls < frames)) {
        window.poll_events();
        ++polls;
    }

    return 0;
}
