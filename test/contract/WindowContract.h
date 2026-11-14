#pragma once

#include <gtest/gtest.h>

#include <loom/Window.h>

#include <GLFW/glfw3.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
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

}  // namespace

TEST(Window, WindowCreateRejectsZeroSize) {
    auto result = loom::Window::create(loom::WindowDesc{
        .title = "zero size",
        .width = 0,
        .height = 480,
        .resizable = true,
    });

    ASSERT_TRUE(!result);
    ASSERT_TRUE(result.error().code == loom::Error::Code::PlatformInitFailed);
    ASSERT_TRUE(!result.error().message.empty());
}

TEST(Window, WindowCreateReportsFramebufferSize) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "framebuffer size",
        .width = 640,
        .height = 480,
        .resizable = true,
    });

    ASSERT_TRUE(window.nativeHandle() != nullptr);
    ASSERT_TRUE(window.isOpen());
    ASSERT_TRUE(window.width() > 0);
    ASSERT_TRUE(window.height() > 0);
}

TEST(Window, WindowMovePreservesHandle) {
    loom::Window first = requireWindow(loom::WindowDesc{
        .title = "move",
        .width = 640,
        .height = 480,
        .resizable = true,
    });

    auto* handle = static_cast<GLFWwindow*>(first.nativeHandle());
    loom::Window moved = std::move(first);

    ASSERT_TRUE(first.nativeHandle() == nullptr);
    ASSERT_TRUE(moved.nativeHandle() == handle);
    ASSERT_TRUE(moved.isOpen());
}

TEST(Window, WindowResizeUpdatesFramebufferSize) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "resize",
        .width = 640,
        .height = 480,
        .resizable = true,
    });

    auto* handle = static_cast<GLFWwindow*>(window.nativeHandle());
    glfwSetWindowSize(handle, 800, 600);
    window.pollEvents();

    int framebuffer_width = 0;
    int framebuffer_height = 0;
    glfwGetFramebufferSize(handle, &framebuffer_width, &framebuffer_height);

    ASSERT_TRUE(framebuffer_width > 0);
    ASSERT_TRUE(framebuffer_height > 0);
    ASSERT_TRUE(window.width() == static_cast<uint32_t>(framebuffer_width));
    ASSERT_TRUE(window.height() == static_cast<uint32_t>(framebuffer_height));
}

TEST(Window, WindowReportsMouseState) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "mouse state",
        .width = 320,
        .height = 240,
        .resizable = true,
    });

    window.pollEvents();
    const loom::MouseState& mouse = window.mouseState();
    EXPECT_FALSE(mouse.left.pressed);
    EXPECT_FALSE(mouse.left.released);
    EXPECT_FALSE(mouse.right.pressed);
    EXPECT_FALSE(mouse.middle.pressed);
    EXPECT_DOUBLE_EQ(mouse.scroll_x, 0.0);
    EXPECT_DOUBLE_EQ(mouse.scroll_y, 0.0);
}

TEST(Window, WindowCloseSetsNotOpen) {
    loom::Window window = requireWindow(loom::WindowDesc{
        .title = "close",
        .width = 320,
        .height = 240,
        .resizable = true,
    });

    auto* handle = static_cast<GLFWwindow*>(window.nativeHandle());
    glfwSetWindowShouldClose(handle, GLFW_TRUE);

    ASSERT_TRUE(!window.isOpen());
    window.pollEvents();
}
