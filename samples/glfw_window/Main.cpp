#include <GLFW/glfw3.h>

#include <CLI/CLI.hpp>

#include <cstdio>

namespace {

void glfw_error_callback(int code, const char* description) {
    std::fprintf(stderr, "GLFW error %d: %s\n", code, description);
}

}  // namespace

int main(int argc, char** argv) {
    int frames = 0;
    CLI::App app{"Loom glfw_window sample"};
    app.add_option("--frames", frames,
                   "Exit after N frames (0 = run until the window closes)");
    CLI11_PARSE(app, argc, argv);

    glfwSetErrorCallback(glfw_error_callback);
    if (!glfwInit()) {
        std::fprintf(stderr, "glfwInit failed\n");
        return 1;
    }

    // Loom targets Vulkan: create the window without an OpenGL context.
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);

    GLFWwindow* window = glfwCreateWindow(1280, 720, "Loom / GLFW window", nullptr, nullptr);
    if (!window) {
        std::fprintf(stderr, "glfwCreateWindow failed\n");
        glfwTerminate();
        return 1;
    }

    std::printf("GLFW %s; window created (1280x720).\n", glfwGetVersionString());
    std::printf("Close the window to exit%s.\n", frames > 0 ? " (frame limit enabled)" : "");

    int polls = 0;
    while (!glfwWindowShouldClose(window) && (frames == 0 || polls < frames)) {
        glfwPollEvents();
        ++polls;
    }

    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
