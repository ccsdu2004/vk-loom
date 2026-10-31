# GLFW (vendored binaries)

- Source: GLFW 3.5.1 WIN64 binary package (`glfw-3.5.1.bin.WIN64`)
- License: zlib/libpng, see `LICENSE.md`
- Upstream: <https://www.glfw.org/>
- CMake target: `loom::glfw`

This copy keeps only the files Loom needs:

| 目录 | 内容 |
| --- | --- |
| `include/GLFW/` | `glfw3.h` / `glfw3native.h` |
| `lib-vc2017/` | `glfw3.lib`（动态 CRT，`/MD`） |
| `lib-vc2019/` | `glfw3.lib`（动态 CRT，`/MD`） |
| `lib-vc2022/` | `glfw3.lib`（`/MD`）、`glfw3_mt.lib`（静态 CRT，`/MT`） |
| `lib-vc2026/` | `glfw3.lib`（`/MD`）、`glfw3_mt.lib`（静态 CRT，`/MT`） |
| `lib-mingw-w64/` | `libglfw3.a`（静态） |

未保留：`docs/`、`glfw3.dll`、`glfw3dll.lib`、`libglfw3dll.a`、`lib-static-ucrt/`。
需要 DLL 版本时使用系统包或 FetchContent。

## CMake 选择规则

`third_party/CMakeLists.txt` 按以下顺序选择：

1. `third_party/glfw/` 存在且编译器匹配时，使用 vendored 静态库；
2. 否则 `find_package(glfw3 CONFIG)`；
3. 否则 `LOOM_FETCH_DEPS=ON` 时 FetchContent 3.4。

MSVC 版本映射：`>= 1950` → `lib-vc2026`，`>= 1930` → `lib-vc2022`，
`>= 1920` → `lib-vc2019`，其余 → `lib-vc2017`。

`LOOM_GLFW_STATIC_RUNTIME=ON` 时优先 `glfw3_mt.lib`（仅 vc2022 / vc2026
提供）；其他版本回退到 `glfw3.lib`。

## Debug CRT 提示

官方 `glfw3.lib` 是 release CRT 构建。Debug 配置链接时 MSVC 可能报
`LNK4098`（默认库冲突）；Release 配置没有该警告。需要干净的 Debug 链接时，
用系统包或 FetchContent 从源码构建 GLFW，或改用 DLL 版本。

## 更新

用新的 GLFW Windows 64-bit 二进制包替换本目录，保留上述子集，并更新
`third_party/README.md` 的版本表。
