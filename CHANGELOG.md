# Changelog

All notable changes to Loom are recorded here. Loom is pre-1.0; API and ABI
stability are not yet promised outside the scope documented in
`doc/17-LOOM-ABI-POLICY.md`.

## Unreleased

### Added

- `benchmark_startup` CTest + `tools/benchmark/run_benchmark.py`: runs a
  headless sample with `LOOM_STARTUP_TIMING=1`, reports median startup and
  first-frame time, and supports an optional `--baseline` threshold for
  regression gating (`ctest -L benchmark`). `Renderer::createHeadless` now emits
  the same startup timing as the windowed path.
- `Renderer::warmupPipeline(material, layout)` pre-creates the default
  forward-pass graphics pipeline (swapchain color + D32 depth, one sample) so
  the first draw does not compile it mid-frame.
- `prototype_demo` now imports mesh/texture assets on a background thread while
  the window shows, uploading on the main thread when ready (non-blocking
  startup).
- Pipeline cache persistence: `LOOM_PIPELINE_CACHE=<path>` loads the cache on
  `Renderer` creation and writes it back on destruction, speeding up pipeline
  compilation across runs.
- Startup timing: setting `LOOM_STARTUP_TIMING=1` logs `Renderer` init phases
  (validate, Vulkan context, services+graph, total) and the first-frame duration
  (pipeline creation + present) to stderr.
- Morphological anti-aliasing: `samples/smaa_demo` detects luma edges and
  applies directional neighborhood blending in two passes. It is a self-contained
  LUT-free approximation; reference SMAA (area/search lookup textures) remains a
  follow-up.
- Temporal anti-aliasing: `samples/taa_demo` renders a jittered scene and
  resolves it against a depth-reprojected history buffer with neighborhood
  clamping. Adds `PassBuilder::readCrossFrame()` for cross-frame resources
  (ADR-030).
- MSAA multi-subpass: `SubpassDesc::resolve_color` / `resolve_depth` /
  `depth_resolve_mode` declare per-subpass resolve; the legacy multi-subpass
  path builds RenderPass2 with resolve attachments. `subpass_demo --mode msaa`
  demonstrates it (ADR-029).
- Legacy render-pass (non-dynamic-rendering) path now supports MSAA color and
  depth resolve through RenderPass2 resolve attachments; `postfx_gallery
  --effect msaa` no longer requires dynamic rendering, and a forced-legacy mode
  test covers it.
- `abi_symbol_regression` test: verifies the core DLL still exports every
  frozen published symbol (`test/abi/required_symbols_loom.txt`); `abi_consumer`
  now exercises a representative slice of the ABI at runtime (CPU-only).
- `RenderGraph::passCount()` and `RenderGraph::setPassEnabled()` for runtime
  pass enable/disable without rebuilding the graph.
- `showcase --aa fxaa|off`: optional FXAA after tone mapping, with the UI
  overlay drawn after AA.
- `postfx_gallery` now exposes its 2x supersampling mode as `ssaa` (`msaa` is
  kept as a compatibility alias) and adds a real 4x MSAA mode using the new
  core resolve path.
- Core MSAA support: `TextureDesc` / `DepthDesc` gain `sample_count`,
  `PassBuilder::resolve()` / `resolveSwapchain()` declare multisample
  resolves, pipelines use the active color attachment sample count, and
  `DeviceCapabilities::max_sample_count` reports device support.
- `samples/common/Passes.h`: composition-based `addCallbackPass()`,
  `addScenePass()`, and `addFullscreenPass()` helpers. `showcase` now uses them
  instead of hand-written pass lambdas; no core pass base class is introduced.
- Extracted `detail::FrameDriver` from `Renderer::Impl`: frame slots, sync,
  command pools, culling scratch, item transforms, pass timing, and submission
  now live in a dedicated internal unit. `RendererImpl` keeps the public
  facade/resource/policy state; the public API is unchanged.
- Added `detail::PolicyServiceAware` / `PolicyServices`: sync, command pool,
  allocator, and cull services are attached through one internal capability
  interface instead of `Renderer` downcasting concrete Vulkan policy types.
- Added `CommandBuffer::capabilities()` / `CommandCapability` and made the
  layout-aware `bindMaterial` overload pure virtual, removing the silent
  fallback for backends that require a vertex layout.
- Added `AllocatorPolicy::isAvailable()`; when VMA is unavailable the factory
  returns an explicit `UnavailableVmaAllocatorPolicy` instead of masquerading
  as a usable VMA policy.
- Split `VulkanGraphBackendPasses.cpp` into multi-pass, transition, and
  swapchain translation units.
- Split `VulkanContextSwapchain.cpp` into frame/recovery units and
  `VulkanCommandBufferBindings.cpp` into descriptor/binding units.
- Added MSAA depth resolve: `PassBuilder::resolveDepth()`,
  `DepthResolveMode`, and `DeviceCapabilities::depth_resolve`; dynamic
  rendering now writes a depth resolve attachment.
- Split `samples/common/Passes.h` into core callback/scene helpers and
  `FullscreenPasses.h`; `showcase`, `shadow_demo`, and the scene/fullscreen
  passes in `postfx_gallery` use the helpers.
- Normalized `TODO.md` to UTF-8 and removed historical mojibake.
- `doc/18-LOOM-DESIGN-REVIEW.md`: holistic review against the framework
  philosophy, OO six principles, and design patterns, with prioritized
  remediation items.

### Changed

- Async buffer and image uploads share a persistent mapped staging ring
  (`VulkanContext::stageAsyncData`) instead of allocating a staging buffer per
  upload; data is copied under the ring lock (concurrent-async-safe) and the
  ring wraps with a device-idle drain to protect in-flight transfers.
- `CpuSortedSubmitPolicy` buckets items by pipeline (first-seen order) and
  sorts by `sort_key` within each bucket instead of a full comparison sort.
- Material binds use a per-material binding→uniform index so uniform upload no
  longer scans bindings×uniforms on every draw.
- Per-command-buffer binding dedup: redundant pipeline binds and repeated
  vertex/index buffer binds are skipped when the state is unchanged.
- Synchronous uploads (`uploadBuffer`) reuse a persistent, growable
  host-visible staging buffer instead of allocating one per upload.
- Async compute/transfer submissions reuse binary semaphores from a
  device-level pool (`VulkanContext::acquireSemaphore` / `releaseSemaphore`)
  instead of creating and destroying one per operation.
- `SyncPolicy::waitForFrame` now returns `Expected<void, Error>` and uses a
  bounded (5s) wait; a GPU hang surfaces as an error and the frame is skipped
  instead of blocking forever (ADR-031).
- `BufferView`, `QueryPool`, and `RecordedCommands` now hide their state behind
  pimpl; their class layout changed (pre-1.0, no ABI promise). The export symbol
  set is unchanged because the classes were already fully exported.
- `postfx_gallery` enables only the passes required by the selected effect, so
  the 2x SSAA scene is not rendered when another effect is active.
- Render graph structural validation (dependency graph, execution order, pass
  render info) is cached until passes or resources change; per-frame barrier
  planning reuses scratch storage and barriers are bucketed per pass.
- Per-draw material binding reuses pipeline/descriptor lookup storage, and
  uniform dynamic offsets are pre-sorted at material creation.
- Per-frame renderer state (culled items, submit waits, command buffer wrapper,
  timing queries) is reused instead of allocated every frame.
- Windows are created hidden by default (`WindowDesc::visible = false`); the
  `Renderer` shows the window after the first recorded frame to avoid a white
  flash during startup. Added `Window::show()`, `Window::hide()`, and
  `Window::visible()`.

### Fixed

- Headless timeline submissions no longer reference a stack-local signal value
  that went out of scope before `vkQueueSubmit`.

## 0.6.0 - 2026-11-28

### Added

- English project README with build, test, sample, and publication status.
- `doc/16-LOOM-POSITIONING.md`: positioning, use-case boundaries, and VSG
  comparison.
- `doc/17-LOOM-ABI-POLICY.md`: published ABI scope, support matrix, rules,
  verification gates, and deprecation process.
- `samples/showcase`: spotlight-lit scene with PCF shadows, bloom, ACES tone
  mapping, dynamic lights, snow particles, impact sparks, and a UI FPS/technology plaque.
- Tabbed `ui_widgets` gallery (960x540): buttons, text, toggles, sliders,
  collections, panels, segments, toasts, pictures, rich text, layout, and
  layout-stress pages.
- Golden scenes for segments, toasts, pictures, rich text, line/spacer layout,
  and layout stress.
- `sample_geometry_check` policy test: samples must use `loom-geometry` for
  cube/sphere/plane primitives.
- ABI tests: `abi_contract_layout`, `abi_exports*`, and
  `abi_consumer_smoke`.

### Changed

- Core DLL and published helper DLLs now use explicit export macros instead
  of `WINDOWS_EXPORT_ALL_SYMBOLS`.
- Core export surface reduced from 11k+ auto-exported symbols to 535 reviewed
  symbols in both Debug and Release.
- Export baselines now cover `loom`, `loom-geometry`, `loom-text`,
  `loom-input`, `loom-animation`, `loom-scene`, `loom-effex`,
  `loom-manipulator`, and `loom-importer`.
- ComboBox popup rows are continuous, with flat item backgrounds and
  `0` spacing.
- SegmentedControl, Toast, ScrollBar, Table, and Tree support texture
  backgrounds; textured states use dark text without color overlays.
- List/Table/Tree scrollbars use the shared `kScrollbarWidth` and visible
  track backgrounds.
- Tree rows collapse on row click and root expand markers are fully visible.
- `README.md` includes the showcase screenshot and explicit publication
  warnings.

### Fixed

- `UIBox` no longer treats a Percent-width child as fixed when the other axis
  is fixed, restoring list row widths.
- Toast stacking now respects `kToastMaxStack` and no longer double-erases
  expired entries.
- `normal_mapping` uses `loom-geometry` plane tangents.
- Theme golden references updated for the current blue skin.

### ABI and publication notes

- Published ABI scope: core `loom` plus the published helper libraries.
- `loom-ui` and `loom-world` remain in-tree but are **not** part of the stable
  published surface. `loom-field` is design-only.
- `loom-ui` and `loom-world` still use automatic DLL exports and may change
  layout and behaviour between builds.
- Support matrix baseline: Windows 10/11 x64, MSVC 2022 (VS 17.x), C++20,
  MSVC dynamic runtime, Vulkan SDK used by the build.
- Consumers should rebuild against 0.6.0. Internal symbols that were previously
  auto-exported are no longer public imports.

### Validation

- Debug and Release full builds pass.
- `golden_ui`: 16/16 pass.
- ABI/policy tests: 11/11 pass (`ctest -R "^abi_"`).
- `ui_contract` and `doc_check --frozen` pass.
