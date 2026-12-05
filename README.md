# Loom

Loom is a C++20 / Vulkan rendering framework focused on explicit renderer
architecture, reusable scene data, and practical sample programs. It is built
around a small core plus independent helper libraries rather than a monolithic
engine.

## Highlights

- Vulkan core with render graph, material/pipeline ownership, frame sync,
  command recording, async transfer, and GPU-driven draw policies.
- Modern C++20 API with `Expected`-style error handling and value-oriented
  resource handles.
- Import layer for OBJ, glTF/GLB, images, and KTX.
- Geometry primitives, FreeType/SDF text, input snapshots/action mapping,
  animation sampling, scene hierarchy, particle/effect helpers, and a
  manipulator toolkit.
- Contract tests, headless GPU tests, visual golden tests, install/export
  checks, and a samples suite.
- One executable per test area, including a single `ui_golden` executable with
  selectable scenes.

## Current status

Current project version: **0.6.0**. The core renderer and the published helper
libraries are usable for development and sample work. The project is still
pre-1.0 and does not promise API/ABI stability yet. The published ABI scope
(core `loom` plus the published helper libraries), support matrix, and
verification plan are documented in
[doc/17-LOOM-ABI-POLICY.md](doc/17-LOOM-ABI-POLICY.md); the data-contract
boundary is summarized in
[doc/07-LOOM-DATA-CONTRACTS.md](doc/07-LOOM-DATA-CONTRACTS.md) §0.5.

Important: **`loom-ui` and `loom-world` are not part of the published library
surface at this time.** They remain in-tree and are built for samples and
internal validation, but should be treated as experimental and unpublished:

- `loom-ui`: widget/layout/theme work is still under active review; APIs and
  rendering behavior may change.
- `loom-world`: terrain/world integration is still a first-slice capability;
  LOD, paging, collision, and cube-sphere work are not part of a published
  contract.
- `loom-field`: design-only; no target, build option, or release schedule.
- `loom-prototype-shaders`: an experimental convenience layer
  (`LOOM_BUILD_PROTOTYPE`); built for samples but not installed/exported, so it
  is outside the published ABI scope.

See [`doc/10-LOOM-LIBRARY-STRUCTURE.md`](doc/10-LOOM-LIBRARY-STRUCTURE.md) for
the module boundaries and [`doc/TODO.md`](doc/TODO.md) for remaining work.

## What Loom is / is not

Loom is a good fit for custom Vulkan renderers, technical tools, headless
rendering, renderer experiments, and small-to-medium C++ scenes that need
explicit control over passes, resources, and ownership.

It is not a replacement for a mature scene-graph ecosystem, a production game
engine, an editor, or a content-complete demo suite. `loom-ui` and `loom-world`
are not published yet; `loom-field` is design-only.

See [doc/16-LOOM-POSITIONING.md](doc/16-LOOM-POSITIONING.md) for the full
positioning, use-case boundaries, and a comparison with VulkanSceneGraph (VSG).

## Requirements

- Windows 10/11 (current primary platform)
- Visual Studio 2022 with the Desktop C++ workload
- CMake 3.20+
- Vulkan SDK with `glslangValidator`
- A Vulkan-capable GPU/driver for GPU samples and tests

Third-party dependencies are vendored or available as submodules. The default
build does not download dependencies.

## Build

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DLOOM_FETCH_DEPS=OFF
cmake --build build --config Debug --parallel
```

Release:

```powershell
cmake --build build --config Release --parallel
```

For a one-command prototype setup (samples on, tests off, deps auto-fetched when
missing), use the shipped CMake presets:

```powershell
cmake --preset prototype-debug
cmake --build --preset prototype-debug --parallel
```

`prototype-release` mirrors it for release builds. See `CMakePresets.json`.

Useful CMake options:

| Option | Default | Purpose |
| --- | --- | --- |
| `LOOM_BUILD_SAMPLES` | `ON` | Build sample programs |
| `LOOM_BUILD_TESTS` | `ON` | Build contract/golden tests |
| `LOOM_BUILD_SHARED_LIBS` | `ON` | Build shared libraries |
| `LOOM_VULKAN_VALIDATION` | `ON` | Enable validation in Debug |
| `LOOM_FETCH_DEPS` | `OFF` | Fetch missing dependencies |
| `LOOM_BUILD_PROTOTYPE` | `ON` | Build the experimental `loom-prototype-shaders` convenience layer (not installed/exported) |

Individual helper libraries can be disabled with `LOOM_BUILD_INPUT`,
`LOOM_BUILD_ANIM`, `LOOM_BUILD_GEOMETRY`, `LOOM_BUILD_SCENE`,
`LOOM_BUILD_TEXT`, `LOOM_BUILD_EFFEX`, `LOOM_BUILD_WORLD`,
`LOOM_BUILD_MANIPULATOR`, and `LOOM_BUILD_UI`.

## Tests

```powershell
ctest --test-dir build -C Debug -L core --output-on-failure
ctest --test-dir build -C Debug -L samples --output-on-failure
```

CPU-only checks (no Vulkan device required):

```powershell
ctest --test-dir build -C Debug -L cpu --output-on-failure
```

Documentation and install checks:

```powershell
python tools/doc_check/doc_check.py --frozen
python tools/install_check/run_install_check.py --config Release
```

## Samples

Build output binaries are written to `output/<Config>/` and sample shaders to
`build/samples/...`. See [`samples/README.md`](samples/README.md) for the full
matrix.

Representative samples:

```powershell
output\Debug\hello_loom.exe --frames 3
output\Debug\prototype_demo.exe --frames 3 --shading pbr
output\Debug\postfx_gallery.exe --frames 3 --effect bloom
output\Debug\scene_demo.exe --frames 3
output\Debug\manipulator_demo.exe --frames 3 --world earth
output\Debug\ui_widgets.exe --frames 3
```

Press `F12` in a sample using `samples/common/FrameLoop.h` to save a PNG under
`screenshots/`.

### Showcase / walkthrough

![Loom showcase](data/showcase/showcase.png)

Run the showcase:

```powershell
output\Debug\showcase.exe
```

It renders a spotlight-lit dragon with PCF shadows, ACES tone mapping, bloom,
FXAA by default (`--aa fxaa|off`), animated lights, falling snow, and periodic impact sparks. The screenshot above is captured
at 1280x720; the UI plaque shows 60 FPS on a typical discrete GPU alongside the
active techniques.

`scene_demo` remains the hierarchical-solar-system walkthrough with animated
orbits, an automatic camera path, HUD text, visibility toggles, and layer
filtering.

For image quality and post-processing, use `postfx_gallery` (`bloom`, `ssao`,
`dof`, `fog`, `godrays`, `fxaa`, `msaa`, `ssaa`) together with `pbr_demo`,
`reflection_demo`, and `skybox`.

## Consuming Loom

```cmake
find_package(Loom CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE loom::loom)
```

Optional published helper targets are discovered from the same package. Do not
depend on `loom::ui` or `loom::world` as stable public dependencies yet.

## Repository layout

```text
loom/loom/              core renderer and platform layer
loom/loom-*/            helper libraries
samples/                sample programs and shared sample utilities
test/                   contract, golden, and install tests
doc/                    design notes, contracts, ADRs, and roadmaps
data/                   sample fonts, images, UI skins, and assets
tools/                  documentation, golden-image, and install checks
third_party/            vendored dependencies
```

## Documentation

- [`doc/04-LOOM-HELLOWORLD.md`](doc/04-LOOM-HELLOWORLD.md) - first renderer
- [`doc/05-LOOM-ARCHITECTURE.md`](doc/05-LOOM-ARCHITECTURE.md) - architecture
- [`doc/07-LOOM-DATA-CONTRACTS.md`](doc/07-LOOM-DATA-CONTRACTS.md) - public contracts
- [`doc/10-LOOM-LIBRARY-STRUCTURE.md`](doc/10-LOOM-LIBRARY-STRUCTURE.md) - module boundaries
- [`doc/15-LOOM-SRP-AUDIT.md`](doc/15-LOOM-SRP-AUDIT.md) - SRP audit and refactors
- [doc/17-LOOM-ABI-POLICY.md](doc/17-LOOM-ABI-POLICY.md) - ABI scope and gates
- [doc/18-LOOM-DESIGN-REVIEW.md](doc/18-LOOM-DESIGN-REVIEW.md) - philosophy, OO principles, and design-pattern review
- [`CHANGELOG.md`](CHANGELOG.md) - release notes and ABI notes
- [`doc/adr/`](doc/adr/) architecture decision records

## Author

ccsdu2004 <283317457@qq.com>

## License

See [`LICENSE`](LICENSE).
