#pragma once

#include <gtest/gtest.h>

#include <Screenshot.h>

#include <loom/Window.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

TEST(ScreenshotContract, CapturesAWindowToPng) {
    auto window = loom::Window::create(loom::WindowDesc{
        .title = "Loom screenshot test",
        .width = 160,
        .height = 120,
        .visible = true,
    });
    if (!window) {
        GTEST_SKIP() << "window creation unavailable";
    }
    window->pollEvents();
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / "loom_window_capture.png";
    ASSERT_TRUE(loom::samples::saveScreenshot(*window, path.string()));
    ASSERT_TRUE(std::filesystem::exists(path));
    EXPECT_GT(std::filesystem::file_size(path), 32u);
    std::filesystem::remove(path);
}

TEST(ScreenshotContract, WritesValidPngHeaderAndData) {
    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / "loom_screenshot_test.png";
    std::vector<unsigned char> rgba(4 * 4 * 4, 255);
    for (size_t index = 0; index < rgba.size(); index += 4) {
        rgba[index] = 220;
        rgba[index + 1] = 32;
        rgba[index + 2] = 96;
    }
    ASSERT_TRUE(
        loom::samples::screenshot_detail::writePng(path.string(), 4, 4, rgba));

    std::ifstream file(path, std::ios::binary);
    ASSERT_TRUE(file);
    std::array<unsigned char, 8> signature{};
    file.read(reinterpret_cast<char*>(signature.data()), signature.size());
    ASSERT_TRUE(file);
    const std::array<unsigned char, 8> expected = {
        0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    EXPECT_EQ(signature, expected);
    file.seekg(0, std::ios::end);
    EXPECT_GT(file.tellg(), 32);
    file.close();
    std::filesystem::remove(path);
}

