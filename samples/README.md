# Loom Samples

每个 sample 只演示一个明确能力，保持数据与渲染分离；shader 在构建时由
`glslangValidator` 编译为 SPIR-V（见 `cmake/LoomShaders.cmake`），所有带 Vulkan
的 sample 都支持 `--frames N`（CLI11 解析，支持 `--help`） 以方便冒烟运行。

纹理与天空盒示例默认读取仓库 `data/` 目录，可用 `--texture` / `--faces` 覆盖。
`data/fonts` 是 `uwe-fonts` 子模块，`text_demo` 默认使用 `SourceHanSans-Regular.otf`。
`samples/common/FrameLoop.h` 提供统一的 `pollEvents` / `beginFrame` / `endFrame` 帧循环。
`samples/common/SceneGallery.h` / `ModelScene.h` / `SkinnedScene.h` 提供合并示例共享的场景、模型与蒙皮资源辅助。
重复 shader 位于 `samples/common/shaders/`，通过 `loom_compile_shader_as()` 编译为目标原有的 `.spv` 名称。
`loom_ext/text/Text.h` 提供共享的字形图集、UTF-8 文本布局与 GPU text renderer。
`FontAtlas::load(path, FontAtlasOptions)` / `TextRenderer::create(renderer, atlas, TextRendererOptions)`
返回 `Expected<..., TextError>`；`update` / `updateBlocks` 显式传入 atlas，并报告顶点数、
缺失字形与未知字号。`FontAtlas` 是只读资源，布局结果保存自己的 `TextLayoutOptions`。

`loom-geometry` 提供 triangle / cube / plane / quad / circle / ellipse / sphere /
cylinder / cone / torus 基础几何；所有 `make*` 返回
`Expected<MeshData, GeometryError>`，并通过 `PrimitiveSpec` / `makePrimitive`
统一分发。

相似场景已合并为模式切换程序，例如 `postfx_gallery`、`model_viewer`、
`gltf_viewer`、`text_demo`、`texture_demo`、`shadow_demo`、`pbr_demo`、
`subpass_demo`、`lod_demo`、`reflection_demo`。完整合并记录见
`doc/14-LOOM-SAMPLE-CONSOLIDATION.md`。默认模式由 `sample_*` 冒烟测试覆盖，
非默认模式使用 `ctest -L modes` 运行。

## 示例列表

| 示例 | 演示能力 | 关键接口 | 设计哲学 |
| --- | --- | --- | --- |
| `hello_loom` | 默认 forward pass + 独立 compute pass | `Renderer`、`PassBuilder::setCallback`、`bindComputeMaterial` / `dispatch`、`setStorage`、`setPushConstants` | 默认值有主见；compute 与图形共用同一套 pass / 资源模型 |
| `triangle_pipeline` | 同一程序内切换普通 / geometry / tessellation 管线 | `--mode rotate\|geometry\|tessellation`、数字键 1-3 | 相似场景用模式切换合并，保留能力检测与回退 |
| `prototype_demo` | 一行加载模型 + 预设管线快速起步 | `PrototypeScene::loadFromFile`、`PrototypePipelineBuilder`、`--mesh` / `--texture` / `--shading solid\|textured\|pbr` | 便利层可选、可绕过；底层仍返回普通 `MeshOwner` / `MaterialOwner` / `TextureOwner` |
| `postfx_gallery` | 后处理画廊：copy / FXAA / MSAA / 2x SSAA / SSAO / DoF / 雾 / god rays / bloom | `--effect copy\|fxaa\|msaa\|ssaa\|ssao\|dof\|fog\|godrays\|bloom`、数字键 1-9、离屏纹理与全屏材质 | 后处理是独立 pass；场景与效果通过模式组合，不复制示例 |
| `model_viewer` | OBJ 模型的光照、卡通、描边与纹理模式 | `--mode lit\|toon\|outline\|textured`、`importObj()`、`MaterialDesc` | 模型数据与渲染风格分离；风格差异留在 shader / culling |
| `gltf_viewer` | glTF / GLB 基础导入、材质与场景图 | `--mode basic\|materials\|scene`、`importGLTF`、`importGltfScene`、`importGltfSceneGraph` | 导入器只给几何 / 材质 / 节点契约 |
| `skinned_demo` | 蒙皮动画、双 clip 混合与实例化蒙皮 | `--mode single\|blend\|instanced`、`importSkinnedGLTF`、joint storage buffer | 蒙皮在 vertex shader；混合是 CPU 关节数据混合 |
| `text_demo` | FreeType 样式、排版、SDF 与世界空间文字 | `--mode styles\|layout\|sdf\|3d`、`FontAtlasOptions` / `TextRendererOptions`、`GlyphRenderMode::Sdf` | 字体只提供 glyph；布局、样式与 3D 顶点生成留在示例 |
| `texture_demo` | 基础纹理、自定义 sampler、纹理数组与 copy/readback | `--mode basic\|custom\|array\|ops`、`importTexture`（自动分发 KTX）、`SamplerDesc`、`sampler2DArray`、`readTexture` | 导入、上传、采样状态与资源操作分层 |
| `shadow_demo` | 单级 shadow map 与 3 级联阴影 | `--mode single\|cascaded`、depth-only pass、级联 split、PCF | 阴影是独立 pass；光照 pass 只消费 shadow texture |
| `pbr_demo` | metallic-roughness PBR 直射光与 IBL | `--mode direct\|ibl`、`toIblMode`、`sampler2DArray` 环境图、GGX + ACES | 环境光是材质输入；采样与 BRDF 在 shader 内 |
| `subpass_demo` | input attachment 与单 render pass 多 subpass（含 MSAA resolve） | `--mode input\|subpasses\|msaa`、`PassBuilder::inputAttachment`、`SubpassDesc::resolve_color` | 输入附件与 subpass 依赖是 pass 契约；仅 legacy render pass |
| `taa_demo` | 时间抗锯齿：抖动投影 + 深度重投影 history | `PassBuilder::readCrossFrame`、Halton 抖动、邻域钳制 | history 是跨帧资源；resolve 只读上一帧 |
| `smaa_demo` | LUT-free 形态学抗锯齿（SMAA 风格近似） | 边缘检测 + 方向混合两 pass | 无预计算 LUT；参考 SMAA 待资产 |
| `lod_demo` | 球体 LOD 与分块地形 LOD | `--mode spheres\|terrain`、距离阈值、裙边接缝隐藏 | LOD 是 CPU 侧 mesh 选择；shader 只负责着色 |
| `reflection_demo` | 镜像相机平面反射与动态 cubemap 探针 | `--mode planar\|cubemap`、镜像 `Camera`、6 面离屏纹理 | 反射是独立 pass；地面 / 球体只消费反射纹理 |
| `instancing_demo` | per-instance 顶点流与相机朝向 billboard | `--mode cubes\|billboards`、`instance_layout`、`drawIndexedInstanced` | 实例布局是材质契约；朝向在 shader 内构造 |
| `debug_tools` | pipeline cache、debug marker / pass timing、fullscreen DPI | `--mode cache\|diagnostics\|fullscreen`、`loadPipelineCache` / `savePipelineCache`、`gpuPassTimings` | 缓存与诊断是运行期工具状态；不支持时降级 |
| `gpu_stats` | HUD 与分 pass GPU 时间统计、CSV 导出 | `FrameContext::gpuPassTimings`、`gpuFrameTimeSeconds`、`--export` | 统计由 frame context 提供；导出是可选工具输出 |
| `scene_benchmark` | 对比 CPU 排序与 GPU-driven 的 CPU 提交耗时 | `Profile::Simple` / `Profile::LargeScene`、逐 item transform SSBO | 用可重复基准数据验证策略组合收益 |
| `multi_pipeline` | 同一帧切换光照、平面着色、线框与半透明 pipeline | shader / `polygon_mode` / `blend_mode` / `depth_write`、`ImmediateSubmitPolicy` | pipeline 由材质状态声明，提交策略只负责顺序 |
| `deferred_lighting` | G-buffer MRT + 全屏延迟光照与移动点光 | `SubpassDesc::colors`、MRT pass、全屏采样 | 几何与光照在独立 pass；G-buffer 是普通图纹理 |
| `secondary_commands` | 复用 secondary command buffer 录制 compute | `createRecordedCommands` / `recordCommands`、`executeCommands` | 录制与执行分离；每个 list 独立 pool |
| `texel_buffer` | uniform texel buffer 与 `samplerBuffer` | `createBufferView`、`Material::setBufferView`、`TexelBufferType` | buffer view 是类型化资源 |
| `skybox` | 6 面天空盒：6 层 2D 数组 + 方向到面映射 | `importTexture`、`sampler2DArray`、`FrameParams` | 用 6 层数组表达天空盒 |
| `ui_widgets` | 控件树布局、事件、Theme XML、stencil clip、Toast | `UIPanel`、`UIVBox` / `UIHBox` / `UIGridLayout`、`UiEvent` | 布局由控件树驱动；渲染共享 `UiRenderTarget` |
| `mouse_control` | 鼠标拖拽旋转、右键复位、滚轮缩放 | `Window::mouseState()`、`MouseState` | 输入是窗口契约；示例只映射到相机 |
| `normal_mapping` | 切线空间法线贴图 + 移动点光 | `FLOAT4` tangent、TBN、`sampler2D` normal map | 法线贴图是材质输入 |
| `point_lights` | 4 个移动点光源前向光照与可见光源标记 | 逐光源 uniform、Blinn-Phong、`SampleHud` | 多光源是材质输入；标记与灯共享数据 |
| `tiled_light_culling` | compute 生成 tile 光源列表，前向 shader 按 tile 取灯 | compute storage buffers、tile indices/counts | 光源裁剪是独立 compute pass |
| `particle_demo` | `ParticleBuilder` 3D 粒子喷泉：cone emitter、生命周期、重力、涡流、湍流、alpha/scale | `ParticleSystem`、`ParticleBuilder`、`ParticleRenderer` | 粒子仿真、billboard 生成、排序与 GPU 上传均由 `loom-effex` 承担 |
| `gpu_particles` | compute 更新粒子 storage buffer，indirect draw 消费 | compute dispatch、indirect 参数缓冲、billboard shader | 粒子状态在 GPU 上 |
| `shader_hot_reload` | 监听 GLSL 变化，运行时重编译并重建材质 | `loom::prototype::PrototypeHotReloadMaterial`、`glslangValidator`、文件 mtime | 热重载是便利层能力，只替换材质 |
| `manipulator_demo` | `--world cube/terrain/sphere/earth` 场景与操纵器 | `Scene`、`World`、`ActionMap`、`CompositeDragger`、`Draggers`、`OrbitCameraManipulator` | OSG 风格 dragger + orbit camera |
| `water` | 多层正弦波水面、解析法线、Fresnel 与深水混合 | 顶点位移、透明混合、`SampleHud` | 水面是材质动画 |
| `morph_target` | 3 个 morph target delta 按动态权重混合 | target storage buffer、权重 uniform、纹理 | 变形目标作为数据 |
| `multiview` | 3 个 viewport 同时显示同一物体不同视角 | `viewport_count`、`setViewports` / `setScissors`、`gl_ViewportIndex` | 多视口是 pipeline/viewport 状态 |
| `geometry_gallery` | 统一接口创建 quad / cube / circle / sphere / cylinder / cone | `PrimitiveSpec` / `makePrimitive`、`Expected` | 几何种类是数据 |
| `scene_demo` | 层级太阳系 + 行星/卫星/环 + 隐藏子树 + layer 过滤 | `Scene::createChild`、`setParent`、`effectiveVisible`、`RenderItemFilter`、`OrbitCameraManipulator` | 父子变换、可见性继承与渲染过滤分离 |
| `headless_offscreen` | 无窗口 headless renderer + 离屏纹理读回 | `Renderer::createHeadless`、`readTexture` | 测试渲染不需要窗口 / swapchain |
| `async_transfer` | 独立 transfer queue 异步上传 buffer + 纹理 | `uploadBufferAsync` / `uploadTextureAsync`、`waitAsyncUpload` | 上传与渲染解耦 |
| `async_compute` | compute pass 提交到独立 compute queue | `PassBuilder::setComputeQueue`、跨队列 semaphore | graph 只声明依赖，队列与同步由 Renderer 负责 |
| `descriptor_indexing` | runtime sampler array + 非均匀索引 | `ImageViewDesc::runtime_array`、`element_samplers` | descriptor 能力显式门控 |

使用 `importObj` / `importGLTF` / `importMesh` / `importTexture` 的示例需要
`#include <loom/LoomImport.h>` 并链接 `loom::importer`；`Loom.h` 不再聚合 importer。
`importMesh` 按 magic / 扩展名自动分发 OBJ / glTF / GLB；`importTexture` 自动分发
stb_image 格式与 KTX，`importKTX` 仅作为底层入口保留。

## 运行

```powershell
cmake --build build --config Debug
build\samples\Debug\postfx_gallery.exe --frames 3 --effect ssao
build\samples\Debug\model_viewer.exe --frames 3 --mode toon
build\samples\Debug\gltf_viewer.exe --frames 3 --mode materials
build\samples\Debug\skinned_demo.exe --frames 3 --mode blend
build\samples\Debug\text_demo.exe --frames 3 --mode sdf
build\samples\Debug\texture_demo.exe --frames 3 --mode array
build\samples\Debug\triangle_pipeline.exe --frames 3 --mode geometry
build\samples\Debug\shadow_demo.exe --frames 3 --mode cascaded
build\samples\Debug\pbr_demo.exe --frames 3 --mode ibl
build\samples\Debug\gpu_stats.exe --frames 3 --export stats.csv
build\samples\Debug\subpass_demo.exe --frames 3 --mode input
build\samples\Debug\lod_demo.exe --frames 3 --mode terrain
build\samples\Debug\reflection_demo.exe --frames 3 --mode cubemap
build\samples\Debug\instancing_demo.exe --frames 3 --mode billboards
build\samples\Debug\debug_tools.exe --frames 3 --mode diagnostics
build\samples\Debug\scene_benchmark.exe --items 2048 --frames 60
build\samples\Debug\manipulator_demo.exe --frames 3 --world earth
build\samples\Debug\geometry_gallery.exe --frames 3
build\samples\Debug\particle_demo.exe --frames 3
build\samples\Debug\water.exe --frames 3
build\samples\Debug\morph_target.exe --frames 3
build\samples\Debug\multiview.exe --frames 3
build\samples\Debug\headless_offscreen.exe --frames 2
build\samples\Debug\async_transfer.exe --frames 2
build\samples\Debug\async_compute.exe --frames 2
build\samples\Debug\descriptor_indexing.exe --frames 2
build\samples\Debug\prototype_demo.exe --frames 3 --shading pbr --texture data/images/abstract-001.png
```

`prototype_demo` 演示 `loom-prototype-shaders` 便利层：`PrototypeScene::loadFromFile`
一步完成网格/材质/纹理导入，`PrototypePipelineBuilder` 提供 `solid` / `textured` /
`pbr` 预设管线。该库默认构建（`LOOM_BUILD_PROTOTYPE=ON`）但不纳入安装导出，属于实验性原型层，可随时下沉回显式 API。

任意基于 `samples/common/FrameLoop.h` 的 demo 在运行时按 `F12`，会将窗口截图保存为 `screenshots/screenshot_<timestamp>.png`。

`scene_benchmark` 默认计时 60 帧，建议用 Release 配置对比；Debug + validation
的数字只用于相对比较，不代表生产性能。输出中的 `gpu_last` 来自
`Renderer::gpuFrameTimeSeconds()`，表示最近一次完成的帧的 GPU 耗时。

## 第三方资源与 shader 来源

`data/images` 下的 PNG 纹理、KTX 纹理数组与 `data/model` 资源来自 `vulkan-cpp-demo`；
`data/images/skansen` 的天空盒照片作者为 Emil Persson（Humus），CC BY 3.0，
完整说明见 `data/images/skansen/readme.txt`。

以下资源/着色器改编自 `vulkan-cpp-demo`（zlib license，作者 ccsdu2004）：

- `samples/model_viewer/assets/dragon.obj`：默认模型；完整许可文本见
  `samples/model_viewer/assets/ATTRIBUTION.md`。
- `samples/triangle_pipeline/shaders/geom.geom`：改编自 `shader/geom-mesh-geom/shader.geom`。
- `samples/triangle_pipeline/shaders/tess.tesc` / `tess.tese`：改编自 `shader/geom-mesh-tess`。
- `samples/model_viewer/shaders/lit.frag`：改编自 `shader/model-light/gl.frag`。
- `samples/model_viewer/shaders/outline.*`：改编自 `shader/model-outline`。
- `samples/model_viewer/shaders/toon.*`：改编自 `shader/model-toon`。

改编文件均在源码头部保留来源说明；原始 zlib 许可要求不得移除版权与许可声明。

## 基于示例暴露的后续接口

这些 sample 只作为“可运行的需求说明”，不在示例中新增公共 API。后续可根据需要抽取：

- `importObj()` 等底层入口与统一 facade 均声明在 `include/loom/import/Import.h`；后续可扩展 UV 通道与材质导入。
- `importMesh()` / `detectImportFormat()` 作为统一 facade；OBJ / glTF / GLB 自动分发，`importTexture()` 自动处理 KTX。
- `Camera` 的 view-projection 辅助与默认相机：减少每个示例手写 `projection() * view()`。
- shader 资产路径 / 预编译规则：目前由各 sample 的 CMake 宏传入目录，后续可收敛为统一资源定位。
- 时间驱动参数已统一通过 `FrameContext::frameParams().time_seconds` 获取；后续可考虑把相机 view-projection 也纳入 `FrameParams` 的显式访问。
