# Loom TODO

> 当前阶段：核心库与已落地扩展的接口收敛、Debug/Release 全量回归均已完成；后续按需求扩展，`loom-field` 保持设计稿、不排期。
> 验证门槛：`cmake --build build --config Debug`、`ctest --test-dir build -C Debug -L core`、`ctest --test-dir build -C Debug -L samples`、Release 同组回归、Release `install_check`、`python tools/doc_check/doc_check.py --frozen`。

## 主库剩余问题

无。

## loom-ui 逐控件测试与修复

> 原则：一次只处理一个控件；固定场景 + 契约测试 + 鼠标命中/截图验收，通过后再进入下一个控件。
> UI golden 统一使用 `ui_golden` 可执行文件，通过 `--scene` 选择场景；服务端测试只保留一个 exe。

- [x] UIButton
  - [x] 固定尺寸下检查背景、文字对齐、hover/pressed 状态
  - [x] 文本或字号变化后标记 layout dirty
  - [x] 点击命中：边缘、移动后坐标
  - [x] golden 截图：normal / hover / pressed
  - [ ] 窗口坐标/DPI 命中测试（与 UiInput 专项一起做）
- [x] UIImageButton
  - [x] 图标/文本/字号变化后标记 layout dirty
  - [x] 点击、hover/pressed、取消、disabled 测试
  - [x] golden 截图：icon / icon+text / hover
- [x] UILabel
  - [x] 左/中/右对齐与换行渲染 golden
  - [x] 文本/字号/换行变化后标记 layout dirty
  - [x] 被动控件：不消费鼠标事件
- [x] UICheckBox / UIRadioButton
  - [x] 文本/字号变化后标记 layout dirty
  - [x] checkbox toggle、outside release 取消、disabled 测试
  - [x] radio group 互斥选择、取消、disabled 测试
  - [x] golden 截图：checkbox off/on、radio off/on
- [x] UILineEdit
  - [x] 文本/字号/占位符变化后标记 layout dirty
  - [x] 光标移动、Delete/Home/End、max length、read-only 测试
  - [x] disabled 不聚焦、不响应输入
  - [x] golden 截图：placeholder / text / focused+caret
- [x] UISlider / UIProgressBar
  - [x] slider 点击/拖动/释放、disabled 测试
  - [x] orientation 变化后标记 layout dirty，natural size 切换
  - [x] progress bar 被动，不消费鼠标事件
  - [x] golden 截图：horizontal slider / progress bar text / vertical slider
- [x] UIListWidget / UITableWidget / UITreeWidget
  - [x] list 滚动与行构建测试
  - [x] table header 不触发选择，正文行点击选择
  - [x] tree 可见行点击选择
  - [x] 字号回退修复：atlas 缺 12/13px 时使用最近字号
  - [x] golden 截图：list + table + tree 同场景
- [x] UIPanel / UIComboBox / UITabWidget
  - [x] panel 内容布局与标题栏拖动测试
  - [x] combo 打开/关闭/选择/外部关闭测试
  - [x] tab 页切换、可见性与信号测试
  - [x] golden 截图：panel + combo + tabs 同场景
- [x] `UiInput` 坐标转换与 DPI 专项测试
  - [x] 使用 framebuffer / window 实际尺寸比例，不再依赖 contentScale
  - [x] `Window::windowWidth/windowHeight` 暴露窗口坐标尺寸
  - [x] `mapWindowPointToFramebuffer` 纯函数契约测试（缩放/零尺寸/1:1）
- [x] `data/ui/grey-ui` theme
  - [x] 恢复 Kenney UI Pack Grey/Double 全量资源并接入 `theme.xml`
  - [x] `UiTheme` 支持 nine-slice `<middle>` 与通用 textColor 映射
  - [x] `Background` 九宫格在小于边框的控件内压缩目标边框
  - [x] `ui_widgets` 默认加载 grey theme 并注册 `grey/*` 纹理
  - [x] `golden_ui_theme`：button / line edit / panel 的 grey theme 渲染验收
  - [x] 当前示例主题切换为 `data/ui/blue-ui` + `data/ui/theme.xml`
- [x] `ui_widgets` 单控件示例
  - [x] 只渲染 Button
  - [x] VBox + 两个 HBox 布局多个 Button
  - [x] 切换为 UILabel + UILineEdit（VBox + 两个 HBox）
- [ ] 纹理皮肤统一规则
  - [x] `UILineEdit`：纹理背景时不再绘制颜色状态/焦点边框
  - [x] `UIPanel`：纹理 body 时不再绘制外围颜色边框
  - [ ] `UIButton/ImageButton`：纹理状态不叠加颜色 fill/outline
  - [ ] `UICheckBox/RadioButton`：支持图片 indicator；纹理时不保留颜色底/边框
  - [ ] `UISlider/ProgressBar`：track/thumb/fill 支持图片；纹理时不叠加颜色层
  - [ ] `UIScrollBar`：箭头、轨道、滑块接入图片
  - [ ] `UIListWidget/UITableWidget/UITreeWidget`：行/表头/分隔线接入图片，纹理时不画硬编码颜色背景
  - [ ] `UIPanel/UIComboBox/UITabWidget/UIToast`：标题、弹层、页签全部使用图片皮肤
  - [ ] 启用 blue-ui 主题；删除 grey-ui 默认路径引用
  - [ ] 每个控件增加纹理主题 golden，禁止出现图片之外的纯色边框/底色

## 规划中

- [x] 将核心与扩展库源码统一收拢到 `loom/`：`loom/loom`、`loom/loom-<module>`；同步 CMake/install/test/sample include 路径。
- [x] 重构 `loom-animation` 为类接口：`AnimationSampler` / `AnimationPose` / `AnimationClip` / `AnimationPlayer`，补 `Expected` 错误契约与越界校验。
- [x] 为 `loom-animation` 增加 importer adapter，并让 `skinned_demo` 复用库内采样/混合。
- [x] 扩展 `loom-manipulator`：free/linear 模式、`DofMask` 自由度锁定、`FlyController`、可扩展 `ManipulatorMode` 接口。
- [x] 增加 OSG 风格对象操纵器内核：`PointerInfo`、`MotionCommand`、`Constraint`、`TransformTargetCallback`、`Dragger`、`CompositeDragger`。
- [x] 实现 OSG 风格内置 dragger：`TranslateAxisDragger`、`TranslatePlaneDragger`、`RotateRingDragger`、`ScaleAxisDragger`、`UniformScaleDragger`、`FreeTranslateDragger`。
- [x] 实现 camera manipulator（`OrbitCameraManipulator` / `FlyCameraManipulator` / `FirstPersonCameraManipulator`），`manipulator_demo` 已迁移到新 dragger + orbit camera。
- [x] 为 `loom-manipulator` 增加 `GridConstraint`、`PlaneConstraint`、`SurfaceConstraint` 与 `DraggerRegistry`。
- [x] 移除旧 `Manipulator` / `ManipulatorMode` / `DragController` 入口，`rayFromScreen` 独立为 `Ray.h`。
- [x] 增加 `GizmoGeometry`：translate/rotate/scale/uniform 的线框几何生成。
- [x] 增加 `GizmoRenderer`（camera-facing line quads + unlit pass），`manipulator_demo` 已显示操作手柄。
- [x] 强化 `loom-scene`：`Expected` 父子错误、children/accessors、可见性继承、`RenderItemFilter`、销毁时 detach 子节点。
- [x] 新增 `samples/scene_demo`：层级太阳系、行星/卫星/环、隐藏子树与 layer 过滤。
- [x] 优化 `loom-scene`：脏变换增量更新、child 邻接、复用 dirty root 队列、effective visibility 缓存、RenderItem reserve。
- [x] 通用 demo 截图：`FrameLoop` 支持 F12，窗口捕获后保存 `screenshots/screenshot_*.png`。
- [x] 重构 `loom-effex`，明确“粒子 + 效果”两个层面并提升 API 抽象层级。
  - [x] 移除 `loom_ext/effex/PostProcess.h`；公开头改为 `Effex.h`（聚合）、`Effects.h`（效果）、`Particles.h`（粒子）。
  - [x] 效果层：新增 `FullscreenEffect`，封装 fullscreen mesh + material + texture/uniform 绑定 + draw；低层 `fullscreenQuad` / sampler 暂时保留。
  - [x] 粒子层：按 uwe 分层新增 `Particle`、`ParticleInitializer`、`ParticleAffector`、`ParticleSystem`、`ParticleBuilder`，使用 `glm` 3D 数据和 CPU update。
  - [x] 新增 `samples/particle_demo`：3D billboard 粒子喷泉，使用 ParticleBuilder 的 cone emitter、生命、重力、涡流、湍流、alpha/scale。
  - [x] 新增 `ParticleRenderer`：相机朝向 billboard、旋转、深度排序、additive/alpha blend、CPU 上传与 draw。
  - [x] 新增 `ParticleEffect` 高层封装：持有 system + renderer，提供 update/render/draw。
  - [x] 补齐 3D emitter / affector 语义（uwe 仅提供 2D 参考）。
    - 3D emitter：Point / Box / Sphere volume+surface / Cone / Cylinder / Disc / Circle。
    - 3D affector：向量重力、3D 点吸引/斥力、任意轴涡流、3D 湍流、drag、平面/地面碰撞。
    - [x] 3D 渲染增强：ViewPlane / Spherical / Cylindrical billboard。
    - [x] 粒子纹理（binding 3，默认 1x1 白色）与 soft particle（binding 4 depth + soft 参数）。
    - [x] GPU 粒子后端：`GpuParticleRenderer` + `gpu_particles` sample 迁移。
  - [x] 作者层：新增 `ParticleEmitter`（spawn transform + enable/update）与 `ParticleEffectRegistry`（命名 effect 管理/update/render/draw）。
  - [x] 将 `shader_hot_reload` 迁移到 `FullscreenEffect`。
  - [x] 将 `deferred_lighting` 迁移到 `FullscreenEffect`；补充 depth_test/depth_write 描述。
  - [x] 将 `postfx_gallery` 迁移到 `FullscreenEffect`，移除 sample 内 fullscreen mesh/material 直连；低层 helper 仅保留为高级入口。
  - [x] 更新 `EffexContract`，覆盖 3D emitter/affector 与 `ParticleRenderer`。
  - [x] 更新安装/导出规则，并验证 Debug/Release core/samples、golden、install_check 与 `doc_check`。

- [x] 增加安装/导出规则与最小外部消费者验证。
  - 安装 `LoomTargets` + `LoomConfig.cmake`，安装核心/几何/导入/文本公开头与 glm。
  - `tools/install_check/run_install_check.py` 安装到临时前缀并构建、运行外部 consumer。
- [x] 为合并 sample 增加 postfx/model/pbr/reflection 固定视角 golden 视觉回归。
  - `test/golden/MergedSceneGolden.cpp` 复用共享场景与 sample shader，新增 `golden_merged_scene_*` 测试。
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
  - [x] 公开头收敛为单一 `loom_ext/text/Text.h`。
  - [x] 增加 `FontAtlas::hasSize()` / `hasGlyph()` 与 `TextLayout::measure()`，补齐常用查询/测量接口。
  - [x] 增加面向使用方的 `TextPainter` / `TextDraw`：构造时绑定字体，绘制时指定文本、字号、位置、颜色与 style。
  - [x] 增加 `TextAlign` / `TextVerticalAlign`，替代 `TextLayoutOptions` 内嵌枚举与 `center_vertically`。
  - [x] 常用文本能力：自动换行 / `wrap_width` 测量宽度限制。
  - [x] 动态字形添加/多图集扩容（已确认不做）。

- [x] `loom-text` 常用接口补强（可选下一阶段）。
  - [x] 增加 word wrap / 测量宽度限制。
  - [x] 支持运行期新增字形与图集扩容（已确认不做）。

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
