#include "Screenshot.h"

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace loom::samples {
namespace screenshot_detail {
namespace {

uint32_t crc32(const unsigned char* data, size_t size) {
    uint32_t crc = 0xffffffffu;
    for (size_t index = 0; index < size; ++index) {
        crc ^= data[index];
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
        }
    }
    return crc ^ 0xffffffffu;
}

void appendU32(std::vector<unsigned char>& out, uint32_t value) {
    out.push_back(static_cast<unsigned char>((value >> 24) & 0xff));
    out.push_back(static_cast<unsigned char>((value >> 16) & 0xff));
    out.push_back(static_cast<unsigned char>((value >> 8) & 0xff));
    out.push_back(static_cast<unsigned char>(value & 0xff));
}

void appendChunk(std::vector<unsigned char>& out, const char type[4],
                 const std::vector<unsigned char>& data) {
    appendU32(out, static_cast<uint32_t>(data.size()));
    const size_t crc_start = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    const uint32_t crc =
        crc32(out.data() + crc_start, out.size() - crc_start);
    appendU32(out, crc);
}

std::vector<unsigned char> deflateStored(
    const std::vector<unsigned char>& raw) {
    std::vector<unsigned char> out;
    out.push_back(0x78);
    out.push_back(0x01);
    size_t offset = 0;
    while (offset < raw.size()) {
        const size_t remaining = raw.size() - offset;
        const uint16_t block =
            static_cast<uint16_t>(remaining > 65535 ? 65535 : remaining);
        const bool final = offset + block >= raw.size();
        out.push_back(final ? 0x01 : 0x00);
        const uint16_t inverse = static_cast<uint16_t>(~block);
        out.push_back(static_cast<unsigned char>(block & 0xff));
        out.push_back(static_cast<unsigned char>((block >> 8) & 0xff));
        out.push_back(static_cast<unsigned char>(inverse & 0xff));
        out.push_back(static_cast<unsigned char>((inverse >> 8) & 0xff));
        out.insert(out.end(), raw.begin() + static_cast<ptrdiff_t>(offset),
                   raw.begin() + static_cast<ptrdiff_t>(offset + block));
        offset += block;
    }
    uint32_t s1 = 1;
    uint32_t s2 = 0;
    for (const unsigned char value : raw) {
        s1 = (s1 + value) % 65521u;
        s2 = (s2 + s1) % 65521u;
    }
    appendU32(out, (s2 << 16) | s1);
    return out;
}

#if defined(_WIN32)
bool captureWindow(const Window& window, std::vector<unsigned char>& rgba,
                   uint32_t& width, uint32_t& height) {
    HWND hwnd = static_cast<HWND>(window.nativeWindowHandle());
    if (hwnd == nullptr) {
        return false;
    }
    RECT client{};
    if (!GetClientRect(hwnd, &client)) {
        return false;
    }
    width = static_cast<uint32_t>(client.right - client.left);
    height = static_cast<uint32_t>(client.bottom - client.top);
    if (width == 0 || height == 0) {
        return false;
    }

    POINT origin{0, 0};
    if (!ClientToScreen(hwnd, &origin)) {
        return false;
    }
    HDC screen = GetDC(nullptr);
    HDC memory = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, static_cast<int>(width),
                                            static_cast<int>(height));
    if (screen == nullptr || memory == nullptr || bitmap == nullptr) {
        if (bitmap != nullptr) {
            DeleteObject(bitmap);
        }
        if (memory != nullptr) {
            DeleteDC(memory);
        }
        if (screen != nullptr) {
            ReleaseDC(nullptr, screen);
        }
        return false;
    }
    HGDIOBJ previous = SelectObject(memory, bitmap);
    const BOOL copied = BitBlt(memory, 0, 0, static_cast<int>(width),
                               static_cast<int>(height), screen, origin.x,
                               origin.y, SRCCOPY);
    bool ok = false;
    if (copied) {
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = static_cast<LONG>(width);
        info.bmiHeader.biHeight = -static_cast<LONG>(height);
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        std::vector<unsigned char> bgra(static_cast<size_t>(width) * height *
                                        4);
        if (GetDIBits(memory, bitmap, 0, height, bgra.data(), &info,
                      DIB_RGB_COLORS) != 0) {
            rgba.resize(static_cast<size_t>(width) * height * 4);
            for (size_t index = 0; index < rgba.size(); index += 4) {
                rgba[index] = bgra[index + 2];
                rgba[index + 1] = bgra[index + 1];
                rgba[index + 2] = bgra[index];
                rgba[index + 3] = 255;
            }
            ok = true;
        }
    }
    SelectObject(memory, previous);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    return ok;
}
#else
bool captureWindow(const Window&, std::vector<unsigned char>&, uint32_t&,
                   uint32_t&) {
    return false;
}
#endif

}  // namespace

bool writePng(const std::string& path, uint32_t width, uint32_t height,
              const std::vector<unsigned char>& rgba) {
    if (width == 0 || height == 0 ||
        rgba.size() < static_cast<size_t>(width) * height * 4) {
        return false;
    }
    std::vector<unsigned char> raw;
    raw.reserve(static_cast<size_t>(width) * height * 4 + height);
    for (uint32_t y = 0; y < height; ++y) {
        raw.push_back(0);
        const size_t row = static_cast<size_t>(y) * width * 4;
        raw.insert(raw.end(), rgba.begin() + static_cast<ptrdiff_t>(row),
                   rgba.begin() + static_cast<ptrdiff_t>(row + width * 4));
    }

    std::vector<unsigned char> png = {0x89, 'P', 'N', 'G', 0x0d, 0x0a,
                                      0x1a, 0x0a};
    std::vector<unsigned char> ihdr;
    appendU32(ihdr, width);
    appendU32(ihdr, height);
    ihdr.push_back(8);
    ihdr.push_back(6);
    ihdr.push_back(0);
    ihdr.push_back(0);
    ihdr.push_back(0);
    appendChunk(png, "IHDR", ihdr);
    appendChunk(png, "IDAT", deflateStored(raw));
    appendChunk(png, "IEND", {});

    std::ofstream file(path, std::ios::binary);
    if (!file) {
        return false;
    }
    file.write(reinterpret_cast<const char*>(png.data()),
               static_cast<std::streamsize>(png.size()));
    return file.good();
}

}  // namespace screenshot_detail

std::string screenshotPath() {
    std::error_code error;
    std::filesystem::create_directories("screenshots", error);
    const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                           std::chrono::system_clock::now().time_since_epoch())
                           .count();
    return (std::filesystem::path("screenshots") /
            ("screenshot_" + std::to_string(stamp) + ".png"))
        .string();
}

bool saveScreenshot(const Window& window, const std::string& path) {
    std::vector<unsigned char> rgba;
    uint32_t width = 0;
    uint32_t height = 0;
    if (!screenshot_detail::captureWindow(window, rgba, width, height)) {
        return false;
    }
    return screenshot_detail::writePng(path, width, height, rgba);
}

}  // namespace loom::samples
