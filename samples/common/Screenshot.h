#pragma once

#include <loom/Window.h>

#include <cstdint>
#include <string>
#include <vector>

namespace loom::samples {
namespace screenshot_detail {

bool writePng(const std::string& path, uint32_t width, uint32_t height,
              const std::vector<unsigned char>& rgba);

}  // namespace screenshot_detail

std::string screenshotPath();

bool saveScreenshot(const Window& window,
                    const std::string& path = screenshotPath());

}  // namespace loom::samples
