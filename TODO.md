# Loom TODO

> 当前阶段：importer / geometry / text 接口重构、CPU CI 与 SRP 审计已完成；剩余 `loom` 核心大文件拆分。
> 验证门槛：`cmake --build build --config Debug`、`ctest --test-dir build -C Debug`、`python tools/doc_check/doc_check.py --frozen`。

## 主库剩余问题

无。

## 规划中

- [x] 为合并 sample 增加 postfx/model 固定视角 golden 视觉回归。
  - `test/golden/MergedSceneGolden.cpp` 复用 `SceneGallery` / `ModelScene`，新增 `golden_merged_scene_*` 测试。
- [x] P2 SRP：拆分 `Material.cpp` 校验与 `MeshData.cpp` builder/factory。
- [x] 按 `doc/15-LOOM-SRP-AUDIT.md` 拆分 `loom` 核心大文件（保持行为不变）。
  - [x] `ResourceFactory.h`：拆出 `MeshGpuData.h` / `MaterialGpuData.h`，工厂头只保留工厂职责。
  - [x] `VulkanContext.cpp`：抽出 `VulkanContextHelpers` 到独立转换/错误辅助头。
  - [x] `VulkanContext.cpp`：拆为 `VulkanContextDevice.cpp` / `VulkanContextBuffers.cpp` / `VulkanContextImages.cpp` / `VulkanContextSwapchain.cpp`，validation 回调独立到 `VulkanValidation.cpp`。
  - [x] `VulkanCommandBuffer.cpp`：拆为 bindings 与 commands 两个单元。
  - [x] `VulkanMaterial.cpp`：SPIR-V 加载、shader module、sampler 辅助独立到 `VulkanMaterialHelpers.h`；descriptor layout/pool 独立到 `VulkanMaterialDescriptors.cpp`。
  - [x] `Renderer.cpp`：拆为 facade/lifecycle、resources、frame、diagnostics，`Renderer::Impl` 独立到 `RendererImpl.h`。
  - [x] `VulkanGraphBackend.cpp`：拆为 helpers、resources、passes 三个单元。
  - 只抽取有独立语义的职责，不为拆而拆；每步跑 core/samples/doc_check。

- [x] 对 `loom` / `loom-text` / `loom-importer` / `loom-geometry` 做单职责（SRP）审计与拆分。
  - 审计报告：`doc/15-LOOM-SRP-AUDIT.md`。
  - `loom-text`、`loom-geometry`、`loom-importer` 接口重构已完成。
  - `loom` 核心 P0/P1 拆分转为上方独立任务。

- [x] 重构 `loom-text` 接口，统一错误模型并消除裸 atlas 生命周期风险（不做兼容）。
  - 新增 `TextError` / `TextErrorCode`，`FontAtlas::load`、`TextRenderer::create/update/updateBlocks` 统一返回 `Expected`。
  - 删除 `TextRenderer` 内部裸 `const FontAtlas*`；`update/updateBlocks` 显式传入 atlas，避免半初始化与悬空。
  - 新增 `FontAtlasOptions`（atlas 尺寸、padding、sizes、sample_text、render mode、preload_ascii）与 `TextRendererOptions`（shader 路径、max vertices、sampler）。
  - 布局缺字号/缺字形不再静默跳过；`TextLayoutResult` 暴露缺失统计。
  - `TextMeshBuilder` 不再重复接收 `TextLayoutOptions`，避免布局与顶点参数不一致。
  - 修复 `Align::Center` 忽略 `x`、`center_vertically` 忽略 `y` 的语义问题。
  - 补充字体/字号/缺字形/atlas 满/顶点超限/shader 缺失/对齐/非法 UTF-8 测试，更新文档与 sample 调用点。

- [x] 重构 `loom-geometry` 接口，去掉双轨错误处理与扁平 god options（不做兼容）。
  - 新增 `GeometryError` / `GeometryErrorCode`，所有 `make*` 统一返回 `Expected<MeshData, GeometryError>`。
  - 删除返回空 `MeshData` 的 `make*`、`tryMake*`、无 options 的 `triangle()` / `cube()`。
  - 按图元类型校验字段并返回具体错误，例如 `segments`、`rings`、`radius`、`minor_radius < major_radius`。
  - 用 `PrimitiveSpec = std::variant<...>` 替代扁平 `PrimitiveOptions`；`makePrimitive` 通过 `std::visit` 单次分发。
  - 拆分独立 `QuadOptions`，禁止通过 `makeQuad` 生成细分网格；统一各图元的 `with_normals` / `with_texcoords` 开关。
  - 更新 `geometry_gallery`、`postfx_gallery` 等 sample 与契约测试，覆盖非法字段、variant 分发、quad 单格语义、法线/UV/bounds。

- [x] 为 `loom-importer` 增加按文件类型自动分发的统一 facade，收敛不专业的格式型接口。
  - 新增 `detectImportFormat()`，优先按 magic 识别内容，扩展名作为提示；大小写不敏感。
  - 新增 `importMesh(path, MeshImportOptions)` 自动分发 OBJ / glTF / GLB。
  - 让 `importTexture(path)` 自动分发 stb_image 格式与 KTX，不再要求调用方区分 `importTexture` / `importKTX`。
  - 统一命名风格（`Gltf` 而非混用 `GLTF`），并保留现有 `importObj` / `importGLTF` / `importGltfScene` / `importGltfSceneGraph` / `importSkinnedGLTF` 作为底层兼容入口。
  - 高级能力仍使用明确入口，因为返回结构不同：材质场景、场景图、蒙皮数据。
  - 补充扩展名与 magic 不一致、大写扩展名、未知格式、`.ktx` 走 `importTexture`、OBJ/GLB 走 `importMesh` 的契约测试。
  - 更新 `LoomImport.h`、导入文档与 sample 调用点；验证 Debug/Release 构建、core/samples 测试与 `doc_check`。

- [x] 让 hosted Windows CI 运行不依赖 Vulkan 设备的契约测试。
  - 使用缺失/无效 `VK_ICD_FILENAMES` 识别可离线运行的测试。
  - 为这些测试添加 `cpu` 标签，覆盖逻辑、导入、策略、资源生命周期等纯 CPU 路径。
  - hosted CI 增加 `ctest -L cpu`；`requires_display` 与 GPU 测试继续只在自托管 runner 运行。
  - 更新 CI workflow、README/文档与测试标签说明。

- [x] 从 `loom` 析出独立几何创建库 `loom-geometry`，与 `loom-animation` 平级（顶层目录 `loom-geometry/`、CMake 目标 `loom::geometry`、公开头 `include/loom_ext/geometry/`）。
  - 迁出现有 `loom/include/loom/builtin/Meshes.h` / `src/resource/BuiltinMeshes.cpp` 的图元工厂，核心不再内置几何生成器。
  - 覆盖：三角形、四边形/平面、圆、椭圆、球、圆锥、圆柱、圆环（torus）等，并保留统一 `PrimitiveType` / `PrimitiveSpec` 入口。
  - 保留 `MeshData` 作为核心输入契约；几何库只依赖核心，不反向污染 `loom`。
  - 所有 `make*` 返回 `Expected<MeshData, GeometryError>`；非法参数返回字段级 `GeometryError`。
  - 补充几何库契约测试（拓扑、法线、UV、边界、非法参数）与 `loom-geometry` CMake/构建集成。
  - 处理兼容性：提供临时兼容层或迁移样例，避免现有 `loom::builtin::meshes` 调用点一次性失效。
  - 更新 `doc/10-LOOM-LIBRARY-STRUCTURE.md`、`doc/05-LOOM-ARCHITECTURE.md`、`samples` 引用与 `loom::geometry` 命名空间说明。
- [x] 梳理并收敛 `loom/src` 中的游离自由函数：把逻辑上属于某个类的实现迁入该类（成员/静态/私有辅助），功能接近的自由函数合并为便利函数。
  - [x] `Renderer.cpp` 内部辅助已迁入 `Renderer::Impl` 静态函数；`TextureService` layout/adopt 已迁入私有静态/成员；`CullPolicies` 已收敛到 `FrustumCuller`；`SubmitPolicies` 已收敛到 `SubmitPolicyHelpers`。
  - [x] 剩余候选：`VulkanCommandBuffer.cpp` 的 descriptor/uniform 辅助、`VulkanMaterial.cpp` 的 shader/sampler/material 创建、`VulkanGraphBackend.cpp` 的 Vulkan 转换辅助、`VulkanContext.cpp` 的转换/校验辅助、`MeshData.cpp` 的内部构造/校验辅助。
  - [x] 保持公开 API 与 ADR 契约：`create*Policy()`、`mesh_data::from*` 等明确设计为工厂/值构造入口的自由函数不强行变成成员；必要时只做薄封装。
  - 验收：无行为变化；更新契约测试；`cmake --build`、`ctest`、`doc_check --frozen` 全部通过。

## 测试缺口

无。
