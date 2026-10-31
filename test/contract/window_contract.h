#pragma once

#include "test_framework.h"

#include <loom/window.h>

#include <GLFW/glfw3.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <utility>

namespace {

loom::Window require_window(loom::WindowDesc desc) {
    auto result = loom::Window::create(std::move(desc));
    if (!result) {
        std::fprintf(stderr, "Window::create failed: %s\n",
                     result.error().message.c_str());
        std::exit(1);
    }
    return std::move(*result);
}

}  // namespace

LOOM_TEST(WindowCreateRejectsZeroSize) {
    auto result = loom::Window::create(loom::WindowDesc{
        .title = "zero size",
        .width = 0,
        .height = 480,
        .resizable = true,
    });

    LOOM_CHECK(!result);
    LOOM_CHECK(result.error().code == loom::Error::Code::PlatformInitFailed);
    LOOM_CHECK(!result.error().message.empty());
}

LOOM_TEST(WindowCreateReportsFramebufferSize) {
    loom::Window window = require_window(loom::WindowDesc{
        .title = "framebuffer size",
        .width = 640,
        .height = 480,
        .resizable = true,
    });

    LOOM_CHECK(window.native_handle() != nullptr);
    LOOM_CHECK(window.is_open());
    LOOM_CHECK(window.width() > 0);
    LOOM_CHECK(window.height() > 0);
}

LOOM_TEST(WindowMovePreservesHandle) {
    loom::Window first = require_window(loom::WindowDesc{
        .title = "move",
        .width = 640,
        .height = 480,
        .resizable = true,
    });

    auto* handle = static_cast<GLFWwindow*>(first.native_handle());
    loom::Window moved = std::move(first);

    LOOM_CHECK(first.native_handle() == nullptr);
    LOOM_CHECK(moved.native_handle() == handle);
    LOOM_CHECK(moved.is_open());
}

LOOM_TEST(WindowResizeUpdatesFramebufferSize) {
    loom::Window window = require_window(loom::WindowDesc{
        .title = "resize",
        .width = 640,
        .height = 480,
        .resizable = true,
    });

    auto* handle = static_cast<GLFWwindow*>(window.native_handle());
    glfwSetWindowSize(handle, 800, 600);
    window.poll_events();

    int framebuffer_width = 0;
    int framebuffer_height = 0;
    glfwGetFramebufferSize(handle, &framebuffer_width, &framebuffer_height);

    LOOM_CHECK(framebuffer_width > 0);
    LOOM_CHECK(framebuffer_height > 0);
    LOOM_CHECK(window.width() == static_cast<uint32_t>(framebuffer_width));
    LOOM_CHECK(window.height() == static_cast<uint32_t>(framebuffer_height));
}

LOOM_TEST(WindowCloseSetsNotOpen) {
    loom::Window window = require_window(loom::WindowDesc{
        .title = "close",
        .width = 320,
        .height = 240,
        .resizable = true,
    });

    auto* handle = static_cast<GLFWwindow*>(window.native_handle());
    glfwSetWindowShouldClose(handle, GLFW_TRUE);

    LOOM_CHECK(!window.is_open());
    window.poll_events();
}
