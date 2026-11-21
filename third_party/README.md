# third_party

Loom 的第三方依赖层。目标是让 `add_subdirectory(loom)` 的使用者只依赖
`loom::loom`，不关心每个库的获取方式。

## 组成

| 依赖 | 方式 | 版本 | 目标 | 许可证 |
| --- | --- | --- | --- | --- |
| glm | vendored | 0.9.9.9 | `loom::glm` | MIT，`glm/LICENSE.md` |
| CLI11 | vendored（header-only） | 2.5.0 | `loom::cli11` | BSD-3-Clause，`CLI11/LICENSE` |
| libktx | vendored | 3.0（reader 子集） | `loom::ktx` | Apache-2.0，`ktx/LICENSE.md` |
| stb_image | vendored | 2.12 | `loom::stb_image` | public domain / MIT，`stb/stb_image.cpp` 头部 |
| tinyobjloader | vendored | 2.0.0 | `loom::tinyobjloader` | MIT，`tinyobjloader/tiny_obj_loader.h` 头部 |
| tinygltf | vendored | 2.9.7 + nlohmann/json 3.11.3 | `loom::tinygltf` | MIT，`tinygltf/LICENSE` / `tinygltf/LICENSE.json` |
| FreeType | vendored | 2.14.3 | `freetype` | FTL / GPLv2，`freetype/LICENSE.TXT` |
| EnTT | vendored（header-only） | 4.0.0 | `loom::entt` | MIT，`entt/LICENSE` |
| GoogleTest | vendored（仅 `LOOM_BUILD_TESTS=ON`） | 1.18.0 | `loom::gtest` | BSD-3-Clause，`googletest/LICENSE` |
| GLFW | vendored 二进制（WIN64 静态库）；缺失时 `find_package` / FetchContent | 3.5.1（vendored） | `loom::glfw` | zlib/libpng，`glfw/LICENSE.md` |
| VulkanMemoryAllocator | `find_path(vk_mem_alloc.h)`（优先 Vulkan SDK 的 `Include/vma`），找不到时 FetchContent | v3.4.0（SDK / fetch） | `loom::vma` | MIT |
| Vulkan | `find_package(Vulkan)` | 使用者安装的 SDK | `Vulkan::Vulkan` | Apache-2.0 / Khronos |

`loom::third_party` 聚合以上依赖，供 `samples/` 与 `test/` 使用。核心 `loom` 只公开
`loom::glm` 与 `Threads`，GLFW / Vulkan / VMA 以 PRIVATE 方式链接；
`loom::importer` 独立承载 importer，并 PRIVATE 链接 tinygltf / stb_image / ktx /
tinyobjloader。`loom::gtest` 只供 `test/` 使用，链接 `GTest::gtest` 与
`GTest::gtest_main`，不进入 `loom::third_party`。`loom::cli11` 只被 `samples/` 使用。
`loom::entt` 是独立 header-only target，预留给 `loom_scene`，不进入核心或
`loom::third_party`；核心 `loom` 不依赖 ECS。

## 来源

vendored 文件来自 `E:\project\vulkan-cpp-demo`（参考实现，HEAD `6c27fe0`）
的 `thirdparty/`。只取源码与许可证，不取参考项目的 CMake 脚本：

- 参考项目把 `glm` 作为 `add_library(glm INTERFACE)`，Loom 改为命名空间目标
  `loom::glm`，避免与使用者的 `glm::glm` 冲突。
- 参考项目把 `stb_image.cpp`、`tiny_obj_loader.cc` 直接 glob 进框架目标；
  Loom 改为独立静态库，依赖边界更清楚。
- 参考项目的 `ktx/CMakeLists.txt` 只编译 6 个 C 文件且不链 `m`；Loom 保留
  reader 所需源码并补上 Unix 下的 `m`。
- 参考项目的 `tiff/` 只有头文件，实际依赖系统 libtiff，且只用于截图保存，因此不导入。
- GLFW 来自 GLFW 3.5.1 官方 Windows 64-bit 二进制包，只保留头文件与静态库
  （`glfw3.lib` / `glfw3_mt.lib` / MinGW `libglfw3.a`）；目录细节见
  `glfw/README.loom.md`。
- CLI11 来自 CLIUtils/CLI11 v2.5.0 官方发布，只使用 header-only 的 `include/` 目录。
- tinygltf 来自 syoyo/tinygltf v2.9.7，JSON 解析使用 nlohmann/json v3.11.3；只编译 GLB/glTF 解析，不启用图像编解码。
- FreeType 来自 gitee `mirrors/freetype2`（2.14.3），关闭 zlib / bzip2 / png / harfbuzz / brotli / hvf，只保留 TTF/OTF 核心字形路径。
- EnTT 来自 skypjack/entt v4.0.0，只保留 `src/entt/`、`LICENSE`、`AUTHORS` 与 `README.md`；使用 C++20，由 `loom_entt` INTERFACE target 暴露。

## 构建

```cmake
add_subdirectory(loom)
target_link_libraries(app PRIVATE loom::loom)
```

Windows 下验证 GLFW 窗口（当前 `samples/glfw_window`）：

```powershell
cmake -S . -B out/build -G "Visual Studio 18 2026" -A x64 -DLOOM_FETCH_DEPS=OFF
cmake --build out/build --config Release --target loom_glfw_window
out/build/samples/Release/loom_glfw_window.exe --frames 1
```

可选开关：

- `LOOM_FETCH_DEPS`（默认 `OFF`）：VMA / GLFW 找不到本地副本时用 FetchContent 拉取。
  离线环境设为 `OFF`，并通过 `find_package` / `find_path` 提供本地副本。
- `LOOM_GLFW_STATIC_RUNTIME`（默认 `OFF`）：使用 `/MT` 静态 CRT 的 `glfw3_mt.lib`；
  同时把全局 `CMAKE_MSVC_RUNTIME_LIBRARY` 设为静态运行时。
- `LOOM_BUILD_SAMPLES`（默认 `ON`）：构建 `samples/` 下的依赖 smoke 程序。
- `LOOM_BUILD_TESTS`（默认 `ON`）：构建 `test/` 契约测试，并启用 vendored GoogleTest；
  `window_contract` 标记为 `requires_display`，可用 `ctest -LE requires_display` 跳过。
- Vulkan SDK 缺失时配置会给出警告，vendored 库仍可单独构建；等实现渲染层时
  再安装 Vulkan SDK。

## 更新 vendored 库

1. 保持目录名不变，整体替换源码目录；
2. 更新本文件的版本表与对应许可证；
3. 重新生成构建目录并至少编译 `loom::stb_image`、`loom::tinyobjloader`、
   `loom::ktx`、`loom::glfw` 与 `samples/glfw_window`；改动 GoogleTest 时额外编译
   `loom::gtest` 并运行 `ctest`；
4. 运行 `python tools/doc_check/doc_check.py`，确认文档引用未漂移。
