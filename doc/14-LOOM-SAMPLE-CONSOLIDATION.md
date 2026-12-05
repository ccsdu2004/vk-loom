# Loom Samples 合并与裁剪方案

> 状态：Completed
> 目标：减少重复 sample，同一渲染场景通过命令行/键盘/鼠标切换模式。
> 结果：sample 目录从 71 个减少到 40 个（不含 `common`），并新增 3D 粒子与复杂场景示例。

## 14.1 原则

- 同一场景、仅最终 shader 或材质状态不同的 sample 合并为一个可执行程序。
- 合并程序保留 `--frames`、`--help` 与现有资源参数（`--model` / `--texture` / `--font` 等）。
- 模式选择使用 `--mode` / `--effect`，同时提供数字键切换。
- 有 golden/smoke 测试引用的 sample 不改名、不合并。
- 删除 sample 时同步更新 `samples/CMakeLists.txt`、`loom_sample_targets`、README 与 assets 归属说明。
- 合并后的 sample 自带所需 shader 与 assets，不依赖被删除 sample 的源码目录。

## 14.2 已完成的合并

| 新程序 | 合并来源 | 模式 |
| --- | --- | --- |
| `postfx_gallery` | `postprocess`, `fxaa`, `msaa`, `ssaa`, `ssao`, `depth_of_field`, `volumetric_fog`, `god_rays`, `bloom` | `--effect copy/fxaa/msaa/ssaa/ssao/dof/fog/godrays/bloom`，数字键 1-9 |
| `model_viewer` | `obj_model`, `toon_model`, `outline_model`, `textured_model` | `--mode lit/toon/outline/textured`，数字键 1-4 |
| `gltf_viewer` | `gltf_model`, `gltf_materials`, `gltf_scene` | `--mode basic/materials/scene`，数字键 1-3 |
| `skinned_demo` | `skinned_animation`, `animation_blending`, `instanced_skinning` | `--mode single/blend/instanced`，数字键 1-3 |
| `text_demo` | `freetype_text`, `text_layout`, `text_sdf`, `text_3d` | `--mode styles/layout/sdf/3d`，数字键 1-4 |
| `texture_demo` | `textured_quad`, `custom_sampler`, `texture_array`, `texture_ops` | `--mode basic/custom/array/ops`，数字键 1-4 |
| `triangle_pipeline` | `rotating_triangle`, `geometry`, `tessellation` | `--mode rotate/geometry/tessellation`，数字键 1-3 |
| `shadow_demo` | `shadow_map`, `cascaded_shadow` | `--mode single/cascaded`，数字键 1/2 |
| `pbr_demo` | `pbr_material`, `ibl_pbr` | `--mode direct/ibl`，按键 I |
| `gpu_stats` | `debug_hud`, `gpu_profiler` | `--export`，按键 E |
| `subpass_demo` | `input_attachment`, `multi_subpass` | `--mode input/subpasses`，数字键 1/2 |
| `lod_demo` | `mesh_lod`, `terrain` | `--mode spheres/terrain`，数字键 1/2 |
| `reflection_demo` | `planar_reflection`, `dynamic_cubemap` | `--mode planar/cubemap`，数字键 1/2 |
| `instancing_demo` | `instancing`, `billboard` | `--mode cubes/billboards`，数字键 1/2 |
| `debug_tools` | `pipeline_cache`, `render_diagnostics`, `fullscreen_dpi` | `--mode cache/diagnostics/fullscreen`，数字键 1-3 |

## 14.3 已删除 / 已吸收

- `glfw_window`：仅创建裸 GLFW 窗口，无 Loom 渲染。
- `loom_window`：仅创建 `loom::Window`，无渲染。
- `blend` / `wireframe`：能力已由 `multi_pipeline` 覆盖。
- `ui_overlay`：`ui_widgets` 的严格子集。
- `earth`：并入 `manipulator_demo --world earth`。
- `postprocess`：并入 `postfx_gallery --effect copy`。
- 其余被合并成员 sample 均已删除，shader 与资产已迁入新的合并程序。

## 14.4 保留的 sample

- golden/smoke：`headless_offscreen`, `async_transfer`, `descriptor_indexing`, `async_compute`
- 独立技术路径：`scene_benchmark`, `shader_hot_reload`, `secondary_commands`, `gpu_particles`, `deferred_lighting`, `tiled_light_culling`, `point_lights`, `normal_mapping`, `morph_target`, `multiview`, `water`, `skybox`, `geometry_gallery`, `mouse_control`, `hello_loom`, `manipulator_demo`
- 合并入口：`postfx_gallery`, `model_viewer`, `gltf_viewer`, `skinned_demo`, `text_demo`, `texture_demo`, `triangle_pipeline`, `shadow_demo`, `pbr_demo`, `gpu_stats`, `subpass_demo`, `lod_demo`, `reflection_demo`, `instancing_demo`, `debug_tools`
- UI 与多 pipeline：`ui_widgets`, `multi_pipeline`

## 14.5 共享辅助与 shader

- 合并 sample 优先复用现有 `samples/common/` 与 `loom-geometry`。
- 已抽取共享场景辅助：
  - `samples/common/SceneGallery.h`：后处理画廊的相机、地面/立方体/球体网格、标准场景对象与 bloom 场景对象。
  - `samples/common/ModelScene.h`：模型 push constants、OBJ 视图网格加载、材质创建与 uniform 辅助、模型世界变换。
  - `samples/common/SkinnedScene.h`：蒙皮模型导入校验、albedo/白纹理、网格/材质/joint buffer 创建与 bind-pose 归一化。
- 每个合并程序使用独立 `LOOM_<NAME>_SHADER_DIR`，内部 shader 目录保持自包含。
- 重复 shader 已收敛到 `samples/common/shaders/`：
  - `model_world.vert` / `model_lit.vert` / `model_uv.vert` / `model_uv_lit.vert` / `object_uv.vert`
  - `textured_world.vert` / `textured.frag`
  - `position.vert` / `position_world.vert` / `fullscreen.vert`
  - `environment.vert` / `empty.frag` / `debug.frag`
  - `text.vert` / `text.frag` / `text_sdf.frag`
- `cmake/LoomShaders.cmake` 提供 `loom_compile_shader_as()`：共享源文件可编译为目标原有 `.spv` 名称，示例运行时代码无需改动。
- 跨程序复用 `common/shaders/text.vert` / `text.frag`；程序特有 shader 保留在各自目录。
- 合并后 `samples` 下已无内容完全相同的重复 shader。
- 新增 `test/golden/MergedSceneGolden.cpp`：复用 `SceneGallery` / `ModelScene` 及 `pbr_demo` / `reflection_demo` shader，对 postfx、model、pbr、reflection 四个合并场景做固定视角 golden 比对。

### 14.5.1 通用 pass helpers 的去向（评估结论）

`samples/common/Passes.h`（`addCallbackPass` / `addScenePass`）与 `samples/common/FullscreenPasses.h`（`addFullscreenPass`）**保留在 sample 层，不上移到 `loom-effex`**：

- `Passes.h` 只是 `RenderGraph::addPass()` 的声明式组合糖，与"效果"无关；放进 `loom-effex` 语义不符，放进核心又违背"核心只做渲染机制"（`10` R1）。
- `FullscreenPasses.h` 虽依赖 `loom-effex::FullscreenEffect`，但它复用 `addCallbackPass`，单独上移会把通用组合层一并拖入 effects 库。
- 这些辅助仍随 sample 演进，pre-1.0 不宜过早纳入发布 ABI。
- 若未来外部确有需求，应新建独立的组合辅助库（或核心级 pass 组合层）并走 ADR，而不是并入 `loom-effex`。

## 14.6 验证

```powershell
cmake --build build --config Debug
ctest --test-dir build -C Debug -L samples --output-on-failure
ctest --test-dir build -C Debug -L core --output-on-failure
python tools/doc_check/doc_check.py --frozen
```

- 合并后的 sample 全部支持 `--frames 1`。
- 保留 golden 引用：`golden_headless_offscreen`, `golden_async_transfer`, `golden_descriptor_indexing`。
- `ctest -L samples`：72/72 通过（41 个默认模式 + 31 个非默认模式）。
- 非默认模式测试使用 `modes` 标签：`ctest -L modes` 覆盖 31 个合并模式组合。
- `.github/workflows/ci.yml`：Windows Debug/Release 构建 + `doc_check`；带 Vulkan 的自托管 runner 可选运行完整 core/samples 测试。

## 14.7 实施状态

- [x] 删除 `glfw_window`, `loom_window`, `blend`, `wireframe`, `ui_overlay`
- [x] 新增 `triangle_pipeline` 并迁移 shader，删除旧成员 sample
- [x] 实现 `postfx_gallery`
- [x] 实现 `model_viewer`, `gltf_viewer`, `text_demo`, `skinned_demo`
- [x] 实现 `texture_demo`, `shadow_demo`, `pbr_demo`, `gpu_stats`
- [x] 实现 `subpass_demo`, `lod_demo`, `reflection_demo`
- [x] 实现 `instancing_demo`, `debug_tools`
- [x] `earth` 并入 `manipulator_demo`
- [x] 更新 CMake、README 与测试列表
- [x] 为合并程序补非默认模式 CTest（`-L modes`，31 个组合）
- [x] 收敛重复 shader 与新增 CI 工作流
