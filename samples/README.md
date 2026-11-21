# Loom Samples

每个 sample 只演示一个明确能力，保持数据与渲染分离；shader 在构建时由
`glslangValidator` 编译为 SPIR-V（见 `cmake/LoomShaders.cmake`），所有带 Vulkan
的 sample 都支持 `--frames N`（CLI11 解析，支持 `--help`） 以方便冒烟运行。

纹理与天空盒示例默认读取仓库 `data/` 目录，可用 `--texture` / `--faces` 覆盖。
`data/fonts` 是 `uwe-fonts` 子模块，`freetype_text` 默认使用 `SourceHanSans-Regular.otf`。
`samples/common/FrameLoop.h` 提供统一的 `pollEvents` / `beginFrame` / `endFrame` 帧循环；`multi_pipeline` 已使用，后续示例可直接复用。
`loom_ext/text/Text.h` 提供共享的字形图集、UTF-8 文本布局与 GPU text renderer；`samples/common/FreeTypeText.h` 保留 `loom::samples` 兼容别名。

`include/loom/builtin/Meshes.h` 提供 triangle / cube / plane / circle / sphere / cylinder / cone 基础几何；球体、圆柱等由 `makeSphere` / `makeCylinder` 等选项结构体生成，可直接用于示例或测试。

## 示例列表

| 示例 | 演示能力 | 关键接口 | 设计哲学 |
| --- | --- | --- | --- |
| `hello_loom` | 默认 forward pass + 独立 compute pass | `Renderer`、`PassBuilder::setCallback`、`bindComputeMaterial` / `dispatch`、`setStorage`、`setPushConstants` | 默认值有主见；compute 与图形共用同一套 pass / 资源模型 |
| `rotating_triangle` | 逐 item `world_transform` 与旋转 | `Renderer::draw(mesh, material, world)`、`MaterialDesc::uniform_buffers`（binding 1） | 场景是数据；变换由提交策略写入，不由材质硬编码 |
| `tessellation` | 细分着色器管线（TCS / TES） | `tessellation_control_shader` / `tessellation_evaluation_shader`、`patch_control_points` | 显式描述管线阶段；缺少设备能力时 `create_material` 返回错误 |
| `geometry` | 几何着色器阶段 | `geometry_shader` | 阶段装配完全由 `MaterialDesc` 声明，框架不做 SPIR-V reflection |
| `obj_model` | OBJ 模型加载、索引网格、相机、Blinn-Phong 光照与 push constants | `importObj()`、`Camera`、binding 1/2 uniform、`push_constants` | 数据契约优先；导入逻辑已收敛为公共 `importObj`，示例只负责渲染 |
| `gltf_model` | glTF / GLB 导入、多 primitive 合并、节点变换与法线光照 | `importGLTF()`、`GltfImportOptions`、`MeshData` | 导入器只负责几何契约；材质 / 蒙皮 / 动画留给后续能力 |
| `skinned_animation` | glTF skin / 动画 + 内嵌贴图、三点光照、鼠标控制旋转 | `importSkinnedGLTF`、joint UBO、`Window::mouseState()`、`--model/--glb` | 导入器只给关节 / 动画 / base color；交互与光照留在示例 |
| `animation_blending` | 两个动画片段交叉淡入淡出 | 双 clip 采样、归一化相位、joint 矩阵混合 | 混合是 CPU 关节数据混合；shader 只消费最终关节矩阵 |
| `instanced_skinning` | per-instance joint storage + GPU 顶点蒙皮 + 多实例 | storage buffer 关节数组、`gl_InstanceIndex`、`drawIndexed(instance_count)` | 蒙皮在 vertex shader；实例偏移/旋转与关节数据分离 |
| `scene_benchmark` | 对比 CPU 排序与 GPU-driven 的 CPU 提交耗时 | `Profile::Simple` / `Profile::LargeScene`、`Renderer::submit`、逐 item transform SSBO | 用可重复的基准数据验证策略组合收益；GPU-driven 路径可利用 storage transform 合并 indirect draw |
| `textured_quad` | 图片文件导入、CPU 像素上传纹理与采样 | `importTexture`、`Renderer::createTexture`、`Material::setTexture`、`MaterialDesc::image_views` | 把“导入图片”和“上传像素”拆成显式 API；示例只负责数据与 shader |
| `textured_model` | 带 UV 的 OBJ + 图片纹理 + 光照 | `importObj(import_texcoords=true)`、`importTexture`、binding 0/1/2 | 资产管线按导入 → 上传 → 材质绑定分层；UV 是可选契约而非强加字段 |
| `outline_model` | 同一 mesh 两次提交：法线外扩 + front-face culling 描边 | `ImmediateSubmitPolicy`、`CullMode::Front`、多个材质同一 frame | 用提交顺序与 culling 表达效果，不引入专用“描边 pass”API |
| `postprocess` | 离屏渲染 + 全屏采样后处理 | `RenderGraph` 多 pass、`createTexture`、pass callback、`Material::setTexture` | 图资源依赖由 read/write 声明表达；后处理只是另一个 pass |
| `bloom` | HDR 离屏场景 + 亮度提取 + 高斯分离模糊 + 合成 | RGBA16_FLOAT 离屏纹理、多 pass 全屏材质、`SampleHud` | bloom 是独立后处理链；场景与合成不共享 shader 状态 |
| `ssao` | 深度重建 view-space 位置/法线 + 半球采样 AO | `RGBA8_SRGB` 场景、`D32` 深度、`R8_UNORM` AO、逆投影 uniform | AO 是独立后处理 pass；合成只消费 AO 与颜色 |
| `depth_of_field` | 基于深度的 CoC 景深模糊，焦点距离动画 | 离屏颜色/深度、线性深度、16-tap 螺旋采样、焦点 uniform | 景深是后处理；聚焦距离是运行时参数 |
| `msaa` | 2x 超采样离屏渲染 + resolve 抗锯齿 | 2x 颜色/深度纹理、linear resolve、全屏合成 | 当前用 supersampling 表达 resolve；MSAA 原生 attachment 待核心扩展 |
| `volumetric_fog` | 深度感知高度雾 raymarch 与透射率合成 | 逆 VP 重建世界射线、24 步 fog 累积、`sampleHud` | 雾是后处理；密度/高度衰减是运行时参数 |
| `god_rays` | 屏幕空间太阳径向模糊与亮度阈值 | 离屏颜色、32-tap radial blur、太阳 UV uniform | 光线是后处理；太阳位置与强度是参数 |
| `tiled_light_culling` | compute 生成 16px tile 光源列表，前向 shader 按 tile 取灯 | compute storage buffers、`gl_GlobalInvocationID`、tile indices/counts、storage light buffer | 光源裁剪是独立 compute pass；片元按 tile 消费可见灯列表 |
| `gpu_profiler` | 分 pass GPU 时间叠加显示与 CSV 导出 | `FrameContext::gpuPassTimings`、`gpuFrameTimeSeconds`、`--export` | 多 pass 计时由 frame context 提供；导出是可选工具输出 |
| `gpu_particles` | compute 更新粒子 storage buffer，indirect draw 消费 | compute dispatch、particle storage buffer、indirect 参数缓冲、billboard shader | 粒子状态在 GPU 上；实例与 draw 参数由 compute 生成 |
| `shader_hot_reload` | 监听 GLSL 文件变化，运行时重编译并重建 pipeline | `glslangValidator`、文件 mtime、`createMaterial` 重建 | 热重载是工具链能力；场景材质只替换 pipeline |
| `manipulator_demo` | `loom-scene` + `loom-input` + `loom-manipulator`：`--world cube/terrain/sphere` 选择立方体、heightfield 地形或 cube-sphere 主体，1-5 切换平移/旋转/缩放/自由移动/均匀缩放 | `Scene`、`World`（heightfield / cube-sphere）、`ActionMap`、`Manipulator`、`rayFromScreen`、`applyDelta` | 场景、输入与操纵器解耦；示例只负责桥接与绘制 |
| `earth` | 程序化地球纹理 + cube-sphere 球体光照；左键拖拽旋转、右键拖拽均匀缩放 | `buildCubeSphere`、程序化 RGBA 纹理、`loom-scene`、`Manipulator`、`SampleHud` | 地球是 cube-sphere 网格 + 纹理；操纵器只修改相机侧场景变换 |
| `fxaa` | 亮度边缘检测 + 方向模糊 | 离屏颜色、全屏 FXAA shader | FXAA 只处理最终颜色；场景 pass 不变 |
| `toon_model` | 卡通分层光照 | 单个 `MaterialDesc`、world-space normal、binding 1/2 | 风格化在 shader 内完成，不扩展材质 API |
| `instancing` | per-instance 顶点流与 `drawIndexedInstanced` | `MaterialDesc::instance_layout`、`Renderer::createBuffer`、`Renderer::drawInstanced` | 实例布局是材质契约；实例数据来自 buffer 而非逐 draw uniform |
| `billboard` | 实例化四边形始终朝向相机，圆形 alpha 精灵 | `instance_layout`、相机 right/up uniform、`drawIndexed(instance_count)` | 朝向在 shader 内由相机基向量构造；实例数据只描述位置/大小/颜色 |
| `terrain` | 4x4 heightmap 分块地形，按距离切换 16/8/4 段 LOD | 分块 mesh、距离选 LOD、裙边隐藏接缝、`SampleHud` | LOD 是 CPU 侧选择；每块独立 mesh，shader 只负责地形着色 |
| `water` | 多层正弦波水面、解析法线、Fresnel 反射与深水混合 | 高分段平面、顶点位移、透明混合、`SampleHud` | 水面是材质动画；反射/折射用颜色近似，不额外 pass |
| `planar_reflection` | 镜像相机反射 pass + 地面屏幕空间反射采样 | 镜像 `Camera`、第二 VP、离屏纹理、`submitItems(override_material)` | 反射是独立 pass；地面只消费反射纹理 |
| `dynamic_cubemap` | 6 面动态探针 + 反射球方向采样 | 6 个面 camera、6 张离屏纹理、方向到面 UV 映射 | 探针是 6 次场景 pass；反射材质按方向选择面 |
| `mesh_lod` | 3 档球体 LOD 与距离切换 | `makeSphere`、不同 segments/rings、距离阈值 | LOD 选 mesh 是 CPU 数据决策；颜色标识当前档位 |
| `morph_target` | 3 个 morph target delta 按动态权重混合 | target storage buffer、`gl_VertexIndex` 索引、权重 uniform、纹理 | 变形目标作为数据；顶点 shader 只做加权累加 |
| `multiview` | 3 个 viewport 同时显示同一物体不同视角 | `MaterialDesc::viewport_count`、`setViewports` / `setScissors`、`gl_ViewportIndex`、instanced draw | 多视口是 pipeline/viewport 状态；对象与材质只提交一次 |
| `geometry_gallery` | `makePrimitive` 统一接口创建 quad / cube / circle / sphere / cylinder / cone，带纹理 | `PrimitiveType` / `PrimitiveOptions`、`makePrimitive`、`importTexture`、`SampleHud` | 几何种类是数据；示例只负责布局、材质与纹理绑定 |
| `wireframe` | `fillModeNonSolid` + 动态 line width | `MaterialDesc::polygon_mode` / `line_width`、`Renderer::capabilities()` | 非实体模式显式声明并受设备能力门控 |
| `blend` | alpha blending 与透明深度写入策略 | `BlendMode::AlphaBlend` / `BlendState`、`depth_write = false`、`ImmediateSubmitPolicy` | 混合顺序由提交顺序表达，不新增专用透明 pass |
| `multi_pipeline` | 同一帧切换多个 graphics pipeline：光照、平面着色、线框与半透明 | `MaterialDesc` 的 shader / `polygon_mode` / `blend_mode` / `depth_write`、`ImmediateSubmitPolicy` | pipeline 由材质状态声明，提交策略只负责顺序 |
| `freetype_text` | FreeType 多种字号 / 颜色 / 粗体 / 斜体 / 下划线 / 删除线文字 | FreeType、`Renderer::createBuffer` / `updateBuffer`、逐顶点颜色与动态顶点缓冲 | 字体只提供 glyph；布局、样式与顶点生成留在示例 |
| `debug_hud` | 半透明背景面板 + FPS / GPU / pass 时间 / draw / instance / pipeline 统计 | `FrameContext::gpuPassTimings()`、`gpuFrameTimeSeconds()`、共享 `FreeTypeText` | HUD 是独立 overlay；背景与文字共用同一 text batch |
| `text_layout` | UTF-8 自动换行、左 / 中 / 右对齐、多文本块共享图集 | `FreeTypeText::TextBlock`、`TextLayoutOptions`、按块 draw range | 布局在示例侧；渲染器只提交多个连续 draw range |
| `text_sdf` | FreeType SDF 字形：清晰缩放、填充与轮廓 | `GlyphRenderMode::Sdf`、`FT_RENDER_MODE_SDF`、SDF 阈值 shader | 距离场只提供覆盖率/距离；轮廓与平滑在 shader 内完成 |
| `text_3d` | 世界空间文字与 billboard 文字 | `FreeTypeText::FontAtlas`、手工生成 3D 顶点网格、`ImmediateSubmitPolicy` | 3D 文字是普通 mesh + 材质；billboard 由相机视图矩阵构造 |
| `ui_overlay` | 2D 面板、背景图、图标与文字叠加 | `loom::ui::UiRenderTarget`、`UiText`、`UILabel`、`UIPicture`、`UIManager` | UI 元素按控件树/绘制顺序叠加；共享同一 swapchain pass |
| `ui_widgets` | `UIPanel` / `UIVBox` / `UIHBox` / `UIGridLayout` 组合的控件面板，可拖拽标题栏、按钮、Slider、ProgressBar、CheckBox、Radio、SegmentedControl、ImageButton、List、Table、Tree、LineEdit、ComboBox、Tab、RichLabel、ContextMenu、Theme XML、stencil rounded clip、Toast | `UIPanel`、`UIVBox`、`UIHBox`、`UIGridLayout`、`UIPicture`、`UILabel`、`UITextButton`、`UiText`、`UiInput` | 布局由控件树驱动；鼠标事件由 `pollWindowEvents` 转成 `UiEvent`；面板/图片/文字共享 `UiRenderTarget` |
| `mouse_control` | 鼠标拖拽旋转、右键复位、滚轮缩放 | `Window::mouseState()`、`MouseState::delta_*` / `pressed` / `scroll_y` | 输入是窗口契约；示例只把状态映射到旋转与相机距离 |
| `deferred_lighting` | G-buffer MRT（albedo / normal / world position）+ 全屏延迟光照与移动点光 | `SubpassDesc::colors`、MRT pass、`RGBA16_FLOAT` G-buffer、全屏采样、`SampleHud` | 几何与光照在独立 pass；G-buffer 是普通图纹理 |
| `pipeline_cache` | `VkPipelineCache` 持久化：首次运行写缓存，后续启动加载并统计 pipeline 数量 / 字节数 | `Renderer::loadPipelineCache` / `savePipelineCache`、`pipelineCount` / `pipelineCacheSize`、`--cache` | 缓存是运行期工具状态；失败时回退为新缓存 |
| `render_diagnostics` | debug marker + pipeline statistics + pass timing 诊断 | `CommandBuffer::debugMarkerBegin/End`、`QueryCommands`、`gpuPassTimings` | 诊断信息与渲染分离；不支持时降级输出 |
| `fullscreen_dpi` | ?????DPI content scale?resize/minimize ???? | `Window::setFullscreen` / `contentScale` / `minimized`?F11/R ??? | ??????????????? framebuffer ?? |
| `shadow_map` | 方向光 shadow map + 3x3 PCF | 多 pass `RenderGraph`、depth-only pass、`submitItems(override_material)`、depth texture 采样 | 阴影是独立 pass；光照 pass 只消费 shadow texture |
| `cascaded_shadow` | 3 级联阴影：视锥切片 ortho 矩阵、逐级 shadow map、3x3 PCF | `RenderGraph` 多 depth pass、`submitItems(override_material)`、级联 split uniform、`SampleHud` | 级联是相机/光源数据；阴影 map 与采样留在 pass / shader |
| `pbr_material` | metallic-roughness PBR：不同金属度 / 粗糙度球体 | Cook-Torrance GGX、逐材质 base/metallic/roughness、ACES tonemap | 材质参数是数据；光照与 BRDF 在 shader 内 |
| `normal_mapping` | 切线空间法线贴图 + 移动点光源 + 屏幕文字说明 | `FLOAT4` tangent、`sampler2D` normal map、TBN、`FreeTypeText` HUD | 法线贴图是材质输入；HUD 在同一 pass 内覆盖场景 |
| `point_lights` | 4 个移动点光源前向光照、衰减、可见光源标记 | 逐光源 uniform、Blinn-Phong、`SampleHud` | 多光源是材质输入；光源位置/颜色每帧上传，标记与灯共享数据 |
| `gltf_materials` | glTF material / 纹理 / sampler 导入；diffuse、normal、occlusion、emissive 与 spec-gloss 回退 | `importGltfScene`、`GltfMaterial`、`GltfTextureInfo`、tangent 顶点布局、`SampleHud` | 导入器只给材质数据；纹理上传、sampler 映射与光照留在示例 |
| `gltf_scene` | glTF 节点层级与局部变换，多 mesh 节点绘制与动画 | `importGltfSceneGraph`、`GltfNode`、`GltfNodeMesh`、按节点 mesh/material 绘制 | 场景图保留局部变换；动画与绘制留在示例 |
| `ibl_pbr` | 环境贴图 IBL：漫反射 irradiance + 粗糙度预过滤高光 + 天空盒背景 | `sampler2DArray` 环境图、mip 采样、GGX + ACES、`inverse_view_projection` | 环境光是材质输入；采样与 BRDF 在 shader 内 |
| `custom_sampler` | 自定义 filter / wrap / anisotropy 与 mip | `SamplerDesc`、`ImageViewDesc::sampler`、`TextureDesc::mip_levels` | 采样状态属于绑定契约，而不是全局硬编码 |
| `texture_ops` | 纹理 copy / clear / readback / save | `Renderer::copyTexture` / `clearTexture` / `readTexture` / `saveTexture` | 图像操作是资源 API；示例只负责调用并展示结果 |
| `texture_array` | KTX1 纹理数组 + `sampler2DArray` | `importKTX`、`TextureDesc::array_layers`、`ImageViewDesc` | 导入与上传分层；数组层数由纹理契约表达 |
| `texel_buffer` | uniform texel buffer 与 `samplerBuffer` | `Renderer::createBufferView`、`Material::setBufferView`、`TexelBufferType` | buffer view 是类型化资源；材质显式声明 texel buffer binding |
| `secondary_commands` | 复用 secondary command buffer 录制 compute | `Renderer::createRecordedCommands` / `recordCommands`、`CommandBuffer::executeCommands` | 录制与执行分离；每个 list 独立 pool，可在工作线程录制 |
| `headless_offscreen` | 无窗口 headless renderer + 离屏纹理读回 | `Renderer::createHeadless`、离屏 `TextureDesc`、`readTexture` | 测试渲染不需要窗口/swapchain；读回是测试契约 |
| `input_attachment` | legacy render pass 的 subpass input attachment | `PassBuilder::inputAttachment`、`MaterialDesc::input_attachments`、`setInputAttachment` | 输入附件是 pass 契约；仅 legacy render pass 路径可用 |
| `multi_subpass` | 单个 render pass 内的多个 subpass | `PassBuilder::setSubpasses`、`SubpassDesc`、上一 subpass 输出作为 input attachment | 多 subpass 共享 render pass/framebuffer；subpass 依赖由后端生成 |
| `skybox` | 6 面天空盒：6 层 2D 数组 + 方向到面映射 | `importTexture`、`sampler2DArray`、pass callback、`FrameParams` | 没有 cubemap 核心 API 时，用 6 层数组和 shader 映射表达天空盒 |
| `async_transfer` | 独立 transfer queue 异步上传 vertex buffer + 纹理，图形队列继续渲染 | `Renderer::uploadBufferAsync` / `uploadTextureAsync`、`waitAsyncUpload`、`DeviceCapabilities::dedicated_transfer_queue` | 上传与渲染解耦；token 只承诺传输完成，资源布局由下一次 graphics 提交同步 |
| `async_compute` | `PassBuilder::setComputeQueue` 将 compute pass 提交到独立 compute queue；`--benchmark` 对比 graphics / compute 提交耗时 | `PassBuilder::setComputeQueue`、`RenderGraph` async pass、binary semaphore 跨队列等待 | compute 与图形提交分离；graph 只声明依赖，队列与同步由 Renderer 负责 |
| `descriptor_indexing` | runtime sampler array + 非均匀索引 + 逐元素 sampler | `ImageViewDesc::runtime_array` / `element_samplers`、`DeviceCapabilities::runtime_descriptor_array` | descriptor 能力显式门控；不支持时回退固定数组 |

使用 `importObj` / `importGLTF` / `importTexture` / `importKTX` 的示例需要
`#include <loom/LoomImport.h>` 并链接 `loom::importer`；`Loom.h` 不再聚合 importer。

## 运行

```powershell
cmake --build build --config Debug
build\samples\Debug\rotating_triangle.exe --frames 3
build\samples\Debug\tessellation_sample.exe --frames 3
build\samples\Debug\geometry_sample.exe --frames 3
build\samples\Debug\obj_model.exe --frames 3
build\samples\Debug\obj_model.exe --frames 3 --model samples\obj_model\assets\cube.obj
build\samples\Debug\gltf_model.exe --frames 3
build\samples\Debug\gltf_model.exe --frames 3 --model data\model\Bee.glb
build\samples\Debug\skinned_animation.exe --frames 3
build\samples\Debug\animation_blending.exe --frames 3
build\samples\Debug\instanced_skinning.exe --frames 3
build\samples\Debug\skinned_animation.exe --frames 3 --animation 1
build\samples\Debug\skinned_animation.exe --frames 3 --glb data\model\Bee.glb
build\samples\Debug\scene_benchmark.exe --items 2048 --frames 60
build\samples\Debug\textured_quad.exe --frames 3
build\samples\Debug\textured_model.exe --frames 3
build\samples\Debug\outline_model.exe --frames 3
build\samples\Debug\postprocess.exe --frames 3
build\samples\Debug\bloom.exe --frames 3
build\samples\Debug\ssao.exe --frames 3
build\samples\Debug\depth_of_field.exe --frames 3
build\samples\Debug\msaa.exe --frames 3
build\samples\Debug\volumetric_fog.exe --frames 3
build\samples\Debug\god_rays.exe --frames 3
build\samples\Debug\tiled_light_culling.exe --frames 3
build\samples\Debug\gpu_profiler.exe --frames 3
build\samples\Debug\gpu_particles.exe --frames 3
build\samples\Debug\shader_hot_reload.exe --frames 3
build\samples\Debug\manipulator_demo.exe --frames 3
build\samples\Debug\manipulator_demo.exe --frames 3 --world terrain
build\samples\Debug\manipulator_demo.exe --frames 3 --world sphere
build\samples\Debug\earth.exe --frames 3
build\samples\Debug\fxaa.exe --frames 3
build\samples\Debug\toon_model.exe --frames 3
build\samples\Debug\instancing.exe --frames 3
build\samples\Debug\billboard.exe --frames 3
build\samples\Debug\terrain.exe --frames 3
build\samples\Debug\water.exe --frames 3
build\samples\Debug\planar_reflection.exe --frames 3
build\samples\Debug\dynamic_cubemap.exe --frames 3
build\samples\Debug\mesh_lod.exe --frames 3
build\samples\Debug\morph_target.exe --frames 3
build\samples\Debug\multiview.exe --frames 3
build\samples\Debug\geometry_gallery.exe --frames 3
build\samples\Debug\wireframe.exe --frames 3
build\samples\Debug\blend.exe --frames 3
build\samples\Debug\multi_pipeline.exe --frames 3
build\samples\Debug\custom_sampler.exe --frames 3
build\samples\Debug\texture_ops.exe --frames 3
build\samples\Debug\texture_array.exe --frames 3
build\samples\Debug\texel_buffer.exe --frames 3
build\samples\Debug\secondary_commands.exe --frames 3
build\samples\Debug\headless_offscreen.exe --frames 2
build\samples\Debug\input_attachment.exe --frames 3
build\samples\Debug\multi_subpass.exe --frames 3
build\samples\Debug\skybox.exe --frames 3
build\samples\Debug\freetype_text.exe --frames 3
build\samples\Debug\debug_hud.exe --frames 3
build\samples\Debug\text_layout.exe --frames 3
build\samples\Debug\text_sdf.exe --frames 3
build\samples\Debug\text_3d.exe --frames 3
build\samples\Debug\ui_overlay.exe --frames 3
build\samples\Debug\ui_widgets.exe --frames 3
build\samples\Debug\mouse_control.exe --frames 3
build\samples\Debug\deferred_lighting.exe --frames 3
build\samples\Debug\pipeline_cache.exe --frames 3
build\samples\Debug\render_diagnostics.exe --frames 3
build\samples\Debug\fullscreen_dpi.exe --frames 3
build\samples\Debug\shadow_map.exe --frames 3
build\samples\Debug\cascaded_shadow.exe --frames 3
build\samples\Debug\pbr_material.exe --frames 3
build\samples\Debug\normal_mapping.exe --frames 3
build\samples\Debug\point_lights.exe --frames 3
build\samples\Debug\gltf_materials.exe --frames 3
build\samples\Debug\gltf_scene.exe --frames 3
build\samples\Debug\ibl_pbr.exe --frames 3
build\samples\Debug\textured_quad.exe --frames 3 --texture data\images\cat.png
build\samples\Debug\texture_array.exe --frames 3 --texture data\images\texturearray_plants_rgba.ktx
```

`scene_benchmark` 默认计时 60 帧，建议用 Release 配置对比；Debug + validation
的数字只用于相对比较，不代表生产性能。输出中的 `gpu_last` 来自
`Renderer::gpuFrameTimeSeconds()`，表示最近一次完成的帧的 GPU 耗时。

## 第三方资源与 shader 来源

`data/images` 下的 PNG 纹理、KTX 纹理数组与 `data/model` 资源来自 `vulkan-cpp-demo`；
`data/images/skansen` 的天空盒照片作者为 Emil Persson（Humus），CC BY 3.0，
完整说明见 `data/images/skansen/readme.txt`。

以下资源/着色器改编自 `vulkan-cpp-demo`（zlib license，作者 ccsdu2004）：

- `samples/obj_model/assets/dragon.obj`：默认模型；完整许可文本见
  `samples/obj_model/assets/ATTRIBUTION.md`。
- `samples/geometry/shaders/geom.geom`：改编自 `shader/geom-mesh-geom/shader.geom`，改为 Loom 的 world-transform 绑定。
- `samples/tessellation/shaders/tess.tesc` / `tess.tese`：改编自 `shader/geom-mesh-tess`，增加 object-space varying 与不对称细分级别。
- `samples/obj_model/shaders/model.frag`：改编自 `shader/model-light/gl.frag`，改为 world-space 光照与 Loom push constants。
- `samples/outline_model/shaders`：改编自 `shader/model-outline`，改为 Loom 的 binding 1/2 与 world-space 法线外扩。
- `samples/toon_model/shaders`：改编自 `shader/model-toon`，改为分层光照与 Loom binding 1/2。

改编文件均在源码头部保留来源说明；原始 zlib 许可要求不得移除版权与许可声明。

## 基于示例暴露的后续接口

这些 sample 只作为“可运行的需求说明”，不在示例中新增公共 API。后续可根据需要抽取：

- `importObj()` 已抽取为公共接口（`include/loom/import/Obj.h`）；后续可扩展 UV 通道与材质导入。
- `Camera` 的 view-projection 辅助与默认相机：减少每个示例手写 `projection() * view()`。
- shader 资产路径 / 预编译规则：目前由各 sample 的 CMake 宏传入目录，后续可收敛为统一资源定位。
- 时间驱动参数已统一通过 `FrameContext::frameParams().time_seconds` 获取；后续可考虑把相机 view-projection 也纳入 `FrameParams` 的显式访问。
