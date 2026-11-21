# Loom TODO

> 当前阶段：数据契约、资源所有权、同步 / 生命周期 / 剔除策略已落地。
> 验证门槛：`cmake --build build --config Debug`、`ctest --test-dir build -C Debug`、`python tools/doc_check/doc_check.py --frozen`。

## 已完成

- [x] `BoundingBox` / `MeshData` / `Camera` 数据契约
- [x] `builtin::meshes` 几何库：triangle / cube / plane / circle / sphere / cylinder / cone，选项可扩展
- [x] `Window`（GLFW）与 `window_contract`
- [x] `OwnedResource` / `ResourceView` / `BorrowedResource` / `SharedResource`
- [x] `DeletionQueue` / `ResourceManager` / `ExternalSemaphore`
- [x] `RenderItem` / `MaterialDesc` / `Mesh` / `Material` / `FrameParams`
- [x] `FrameContext` 只读接口
- [x] `SyncPolicy`（外部同步）/ `LifetimePolicy`（Auto、Manual）/ `CullPolicy`（None、Frustum）
- [x] 策略实现隐藏到 `src/policy`，公开 `create*Policy()` 工厂（ADR-020）
- [x] `Predef.h` 统一前置声明；GoogleTest + `gtest_discover_tests`
- [x] `doc_check` 与 ADR 索引
- [x] `CommandBuffer` 最小抽象接口（`bindMaterial` / `draw` / `drawIndexed` / 动态状态 / `escapeHatch`）
- [x] `SubmitContext` + `SubmitPolicy` 接口与工厂（`createCpuSortedSubmitPolicy` / `createImmediateSubmitPolicy`）
- [x] `SubmitPolicyContract`：recording fake 验证排序、逐 item `world_transform`、`override_material`、不跨帧持有
- [x] `BackendPolicy` / `AllocatorPolicy` / `CommandPoolPolicy` / `PresentPolicy` 接口、工厂与契约测试
- [x] `Profile` 纯数据 + `Simple()` / `Compatible()` / `LargeScene()` / `Expert()`（GPU / timeline 暂用 CPU 占位）
- [x] `RenderGraph` / `PassBuilder` 接口与 CPU 图执行实现
- [x] `RenderGraph` 定义期、依赖分析、环检测、swapchain 输出校验、`execute()`、`exportDot()` / `exportJson()`
- [x] `RenderGraphContract`：声明期、编译期、执行顺序、资源生命周期与导出
- [x] `Renderer` 与设备 / swapchain / 命令缓冲基础（Vulkan instance / surface / device / swapchain / acquire-submit-present；`RendererContract` 验证建帧与策略切换）
- [x] 默认 forward pass 注入、CPU 侧 cull → graph execute 帧循环；mesh / material 仍为 CPU 侧对象
- [x] 图资源（color / depth / buffer）Vulkan 后端创建与销毁
- [x] `compile()` 规划资源屏障与布局（Undefined → attachment → sampled），`execute()` 在 pass 前注入；`exportJson()` 输出 `barriers`
- [x] `RenderGraphBackend` + `VulkanGraphBackend`；`RenderGraphContract` / `RendererContract` 覆盖屏障计划、资源创建与离屏图执行
- [x] Mesh GPU 上传：staging → device-local vertex/index buffer，`MeshGpuData` 内部句柄与弱引用安全释放；`RendererContract` 覆盖非索引/索引 mesh 与 Renderer 先销毁路径
- [x] ADR-021：`Mesh::vertexLayout()` / `vertexBuffer()` / `indexBuffer()`；layout-aware `CommandBuffer::bindMaterial`；`SubmitPolicy` 在材质前绑定 mesh buffer（`SubmitPolicyContract` 覆盖）
- [x] Material GPU：SPIR-V 文件加载、shader module、descriptor set layout/pool/set、pipeline layout、按 `VertexLayout` 缓存的 graphics pipeline
- [x] Dynamic rendering：device 扩展/feature、pass begin/end、swapchain color attachment、viewport/scissor、present 布局转换
- [x] `samples/hello_loom`：预编译 `triangle.vert.spv` / `triangle.frag.spv`，默认 forward pass 实际绘制三角形
- [x] Debug Vulkan validation layer（`LOOM_VULKAN_VALIDATION`）与 debug messenger；sample / renderer tests 无 validation 报错
- [x] 跨帧屏障使用 backend 记录的 `last_usage`；`BufferDesc::usage_flags` 白名单过滤
- [x] swapchain 尺寸图资源在 resize 时重建；Mesh / Material GPU 资源注册到 Renderer，Renderer 先销毁时也能释放
- [x] `TimelineSyncPolicy` 接入真实 Vulkan timeline semaphore：信号随 queue submit、复用时等待、销毁前 reset
- [x] `FenceArraySyncPolicy` 接入真实 VkFence 数组：slot 复用时等待、提交时信号，`Renderer` 支持 timeline ↔ fence 运行时切换
- [x] 默认 forward pass 创建并写入 D32 深度附件；pipeline cache 按 pass 实际 depth format 缓存，`requires_depth` 控制 depth test/write
- [x] 提交失败时恢复 fence slot；beginFrame 只在成功路径 reset fence；resize 重建失败记录日志；LegacyRenderPass 缺失返回 `NotImplemented`
- [x] `MaterialDesc::image_views` 的 sampled image / sampler 绑定：图纹理暴露 native view，`bindMaterial` 写入 combined image sampler descriptor
- [x] `Renderer.GraphTextureFeedsMaterialDescriptor` 覆盖图纹理 → 材质 descriptor 的离屏采样路径
- [x] `CommandPoolPolicy` 接入真实 VkCommandPool/VkCommandBuffer；per-frame slot 复用、提交/重置/释放走策略
- [x] 资源 retire 值改为 Renderer 单调计数，避免切换 sync policy 后 command pool / deletion queue 的 timeline 回退
- [x] `setPresentPolicy` 主动请求 swapchain 重建；GPU 资源注册改为 weak_ptr，避免只增不减
- [x] GPU-driven compute 基础设施：storage / indirect buffer 使用 `BufferDesc::usage_flags` 创建，host-visible 时暴露 mapped 指针
- [x] Compute pipeline：`VulkanPipelineCache` 支持 compute shader，`VulkanComputePipeline` 负责 descriptor layout / set、push constant 与 dispatch
- [x] `GpuCullPolicy` 通过 compute 写入可见索引 / 逐 item indirect 命令；`GpuDrivenSubmitPolicy` 走 `vkCmdDrawIndexedIndirect`；无 compute 或后端未就绪时保留 CPU fallback
- [x] 独立 transfer / compute queue family 探测与队列请求；`Renderer::uploadBufferAsync` / `enqueueAsyncCompute` 提供异步提交 token
- [x] `VK_EXT_descriptor_indexing` 能力门控、runtime sampler array 与 `DeviceCapabilities::descriptor_indexing`
- [x] golden image 确定性 headless 渲染、PPM 容差比较工具与 CTest 集成

## 下一步

### 1. Vulkan 后端

- [x] VMA 接入：CMake 从 Vulkan SDK（`Include/vma`）找到 VMA 并编译实现；`VulkanContext` 的 buffer 分配/释放改走 VMA
- [x] `VulkanGraphBackend` 的 graph buffer 分配/释放改走 VMA
- [x] `VulkanGraphBackend` 的 graph texture 分配/释放改走 VMA（`vmaCreateImage` / `vmaDestroyImage`；swapchain 图像由驱动创建，VMA 不接管）
- [x] `AllocatorPolicy` 接入 VMA：`VmaAllocatorPolicy` attach 后分配 Vulkan buffer；`VulkanContext` 的 buffer 分配路由到 `profile.allocator`
- [x] graph backend buffer 分配改走 `VulkanContext::createBuffer`，与 mesh / material 一样经过 `AllocatorPolicy`
- [x] graph texture 分配改走 `VulkanContext::createImage`，同样经过 `AllocatorPolicy`（新增 image 分配契约）

### 2. GPU-driven

- [x] 修复 GPU cull 正确性：非索引 mesh 也走 `vkCmdDrawIndirect`（与索引命令共用 5-uint 槽位）；被剔除项写入 0 count，无需 CPU 回读
- [x] GPU-driven 提交批处理：连续且共享同一 mesh / material / 索引类型的 item 合并为一次 indirect draw；仅对未声明逐 item transform binding 的材质启用（`multiDrawIndirect` 级别）
- [x] 逐 item transform SSBO：`MaterialDesc::item_transform_buffer_binding` + `SubmitContext::item_transforms`；CPU 路径用 `firstInstance`、GPU 路径由 compute 写入 item index，shader 用 `gl_InstanceIndex` 索引，storage 材质也可合批
- [x] 增加 GPU-driven 回读测试：校验 indirect 命令的 `indexCount`、剔除项 0 count、`visible_count` 与 `visible_indices`
- [x] 补充 GPU-driven 设计说明 / ADR（`ADR-022`：compute binding、帧槽复用、无 compute 时的 CPU fallback）
- [x] 多实例 indirect draw：共享 mesh / material 且使用 per-instance transform 的连续可见 run 写成一条 `instanceCount` / `firstInstance` 命令；部分剔除时回退逐 item 命令；`drawIndirectFirstInstance` 能力门控

### 3. 着色器与描述符能力

- [x] `MaterialDesc` / descriptor 支持 storage buffer（SSBO）绑定与逐帧写入（`storage_buffers` + `setStorage`）
- [x] 图形 pipeline 支持 push constants：pipeline layout、`CommandBuffer` 提交接口与材质侧声明（`push_constants` + `setPushConstants`）
- [x] 完善 uniform buffer 支持：多 binding、动态偏移与按帧更新语义（每材质 1024 个对齐切片，`bindMaterial` 逐次选择新偏移）
- [x] 细分着色器（TCS / TES）用例：pipeline 阶段装配、patch 输入与契约测试
- [x] 几何着色器用例：pipeline 阶段装配、输出布局与契约测试
- [x] 计算着色器独立用例：`MaterialDesc::compute_shader` + `CommandBuffer::bindComputeMaterial` / `dispatch`（通过 pass callback 使用，不局限于 GPU cull）
- [x] 为上述能力补充 sample 与 contract 测试（`hello_loom` 增加 compute + SSBO + push constant pass；材质 / Renderer / SubmitPolicy 契约测试覆盖各阶段）

### 4. 示例驱动接口（后续）

- [x] `importObj()`：公共 OBJ 导入接口（`include/loom/import/Obj.h`），`obj_model` 示例已改用该接口
- [x] `Camera::viewProjection()` 辅助，`obj_model` 已改用
- [x] 默认相机：未注册 `Camera` 时使用 45° 透视、eye `(0,0,3)` 看向原点，aspect 随 swapchain 更新
- [x] shader 资产路径 / 预编译规则统一：`cmake/LoomShaders.cmake` 在构建时调用 `glslangValidator`，示例只保留 `.vert/.frag/.geom/.tesc/.tese/.comp` 源码
- [x] time-driven 参数统一注入：`FrameContext::frameParams()` 暴露 `FrameParams`，示例改用 `frameParams().time_seconds`
- [x] `samples/README.md` 记录示例与后续接口方向
- [x] 示例命令行统一使用 CLI11：`--frames` / `--model` / `--items` 与自动生成的 `--help`
- [x] `scene_benchmark`：对比 `Simple + CpuSorted` 与 `LargeScene + GpuDriven + GpuCull` 的 CPU 提交耗时
- [x] `Renderer::createTexture` + `textured_quad` 示例：CPU 像素上传、采样与 `Material::setTexture` 路径
- [x] `importTexture()`：从图片文件导入 RGBA8 像素，`textured_quad` 已改用该接口
- [x] `importObj(import_texcoords=true)`：可选 UV 通道 + `textured_model` 示例（OBJ + 图片纹理 + 光照）
- [x] `outline_model` 示例：同 mesh 两次提交 + 法线外扩 + front-face culling 描边
- [x] `postprocess` 示例：离屏 color texture + 全屏采样 pass，验证 RenderGraph 多 pass 资源依赖
- [x] GPU timestamp 查询：`Renderer::gpuFrameTimeSeconds()`，帧槽复用时读取上一帧 GPU 时间；benchmark 输出 `gpu_last`
- [x] `toon_model` 示例：分层卡通光照；`ReportsGpuFrameTimeWhenSupported` 覆盖 GPU 计时 API

- [x] 示例默认使用 `data/` 高分辨率纹理、KTX 纹理数组与 skansen 天空盒；新增 `skybox` 示例
- [x] `multi_pipeline` 示例：同一帧绘制光照、flat、线框与 alpha blending 四种 pipeline
- [x] glTF / GLB 导入：`importGLTF()` 合并默认场景的 triangle primitive，应用节点变换，支持可选 TEXCOORD_0；新增 `gltf_model` 示例与契约测试
- [x] `samples/common/FrameLoop.h`：统一示例的 poll / beginFrame / endFrame 帧循环，`multi_pipeline` 已改用
- [x] `samples/common/FreeTypeText.h`：共享字形图集、UTF-8 布局、样式与 GPU text renderer
- [x] importer 分库：新增 `loom::import`，核心 `loom` 不再链接 importer 依赖；`LoomImport.h` 聚合 import 头
- [x] 辅助库首切片：`loom_input`（键鼠动作映射）、`loom_anim`（clip 采样/pose 混合）、`loom_scene`（ECS/层级/双精度变换/RenderItem 提取）
- [x] `loom_text` 首切片：`loom_ext/text/Text.h` 字形图集、布局与 renderer；samples 保留兼容别名
- [x] `loom_effex` 首切片：`loom_ext/effex/PostProcess.h` fullscreen quad 与 sampler 辅助
- [x] `loom_world` 首切片：double HeightField、双线性采样/法线、`buildTerrainChunk`、`World` scene 包装
- [x] `loom_manipulator` 首切片：translate/rotate/scale/universal/uniform-scale、射线拾取、轴/平面/环手柄、变换增量；新增 `manipulator_demo`
- [x] `earth`：程序化地球纹理 + 球体光照与自转

### 5. vulkan-cpp-demo 能力差距

> 对照 `F:\project\vulkan-cpp-demo\demo` 的示例能力整理；标 [x] 的已覆盖。

#### 5.1 正确性与能力门控

- [x] `multiDrawIndirect` / `drawIndirectFirstInstance` 能力门控：compute 按能力写 `firstInstance`，不合批 / storage transform 回退 CPU；可用 `LOOM_DISABLE_MULTI_DRAW_INDIRECT` / `LOOM_DISABLE_DRAW_INDIRECT_FIRST_INSTANCE` 验证
- [x] `shaderDrawParameters` / `gl_DrawID` 能力查询，为后续按 draw 索引取数据预留（设备创建时启用 feature，`Renderer::capabilities()` 暴露；`LOOM_DISABLE_SHADER_DRAW_PARAMETERS` 可验证回退）
- [x] 设备 feature 查询面扩展（fillModeNonSolid、multiViewport、pipelineStatisticsQuery 等；`DeviceCapabilities` 同时暴露口径/限制）
- [x] 回退开关矩阵：descriptor indexing / push descriptor / multi draw indirect / dedicated compute & transfer queues 的 `LOOM_DISABLE_*` 契约测试
- [x] LegacyRenderPass 全量契约矩阵：`renderer_contract_legacy` / `ui_contract_legacy`（`LOOM_FORCE_LEGACY_RENDER_PASS=1`）

#### 5.2 纹理与采样

- [x] 自定义采样器：`ImageViewDesc::sampler` 支持 filter / wrap / mip / anisotropy 配置（`SamplerDesc`；`custom_sampler` 示例）
- [x] 纹理数组：`TextureDesc::array_layers` 真正支持上传、2D_ARRAY view 与 descriptor 采样（`RendererContract` 覆盖）
- [x] KTX 纹理导入：`importKTX()` 支持未压缩 KTX1（RGB8/RGBA8、mip 计数、texture array；KTX2 / 压缩格式仍不支持）
- [x] 图像操作 API：`Renderer::copyTexture` / `blitTexture` / `clearTexture` / `readTexture` / `saveTexture`（含 mip 自动生成与 PPM 导出；`texture_ops` 示例）
- [x] 纹理格式扩展：sRGB/UNORM 双格式、R8/RG8/BGRA8/R16F/RG16F（压缩格式仍不支持）

#### 5.3 管线与命令录制

- [x] Input attachment（legacy render pass 单 subpass）：`MaterialDesc::input_attachments`、`PassBuilder::inputAttachment`、`BackendPolicy::supportsSubpassInput()` 门控、`samples/input_attachment`
- [x] 多 subpass：`PassBuilder::setSubpasses`、同一 render pass 内多个 subpass、subpass 依赖 / layout 转换与上一 subpass 输出作为 input attachment（`samples/multi_subpass`）
- [x] Secondary command buffers：`Renderer::createRecordedCommands` / `recordCommands` + `CommandBuffer::executeCommands`；支持多线程录制（compute/transfer pass）
- [x] Push descriptors（`VK_KHR_push_descriptor`；`MaterialDesc::push_descriptors`，不支持时创建失败，可用 `LOOM_DISABLE_PUSH_DESCRIPTOR` 验证回退）
- [x] Uniform / storage texel buffer：`BufferView` + descriptor 类型（`Renderer::createBufferView`、`Material::setBufferView`）
- [x] 动态状态扩展：line width、polygon mode、multi-viewport 接口与 fillModeNonSolid 用例（`MaterialDesc::polygon_mode` / `line_width` / `viewport_count`；`CommandBuffer::setViewports`；`wireframe` 示例）
- [x] 实例化绘制：`MaterialDesc::instance_layout` + `RenderItem::instance_buffer` + `Renderer::drawInstanced`（与 storage transform 路径互补；`instancing` 示例）

#### 5.4 Query 与诊断

- [x] Query pool 扩展：occlusion query、pipeline statistics（`Renderer::createQueryPool` / `readQueryPool`、`CommandBuffer::beginQuery` / `endQuery`）
- [x] GPU 计时结果扩展到 `FrameContext` / benchmark 的分阶段统计（`gpuPassTimings()`，`scene_benchmark` 输出每个 pass 的 GPU 时间）

#### 5.5 示例补齐

- [x] blend / alpha 示例（`samples/blend`）
- [x] 自定义 sampler 示例（`samples/custom_sampler`）
- [x] texture copy / blit / clear / save 示例（`samples/texture_ops`）
- [x] storage texel buffer / uniform texel buffer 示例（`samples/texel_buffer`）
- [x] texture array / KTX 示例（`samples/texture_array`）
- [x] input attachment / subpass 示例（`samples/input_attachment`，legacy render pass）
- [x] secondary command buffer 示例（`samples/secondary_commands`）
- [x] wireframe（fillModeNonSolid）示例（`samples/wireframe`）；multi-viewport 接口已暴露
- [x] instancing 示例（`samples/instancing`）

### 6. 示例扩充到 64 个（当前 69 / 目标 64；含 6.7 替换候选）

> 现有示例覆盖基础管线、纹理、多 pass、GPU-driven、glTF 与天空盒。以下按能力域补齐到 64 个；每条先作为可运行需求说明，核心 API 缺口在实现时再补 ADR。

#### 6.1 光照与材质（8）

- [x] `shadow_map`：方向光单级 shadow map（depth-only pass + 光空间矩阵 + 3x3 PCF）
- [x] `cascaded_shadow`：3 级联阴影（视锥切片 + 每级 ortho 光矩阵 + 3x3 PCF + HUD）
- [x] `point_lights`：4 个移动点光源前向光照（逐光源衰减、范围与可见标记）+ FreeType HUD
- [x] `pbr_material`：metallic-roughness PBR + 多材质球体 + ACES tonemap
- [x] `normal_mapping`：切线空间法线贴图 + 移动点光源 + FreeType HUD（帧率 / 测试点）
- [x] `ibl_pbr`：skansen 环境图、mip 近似 irradiance、粗糙度预过滤高光与天空盒背景
- [x] `deferred_lighting`：G-buffer + 延迟光照 pass
- [x] `tiled_light_culling`：compute 生成 per-tile 光源列表 + 前向 tiled 光照

#### 6.2 文字与 UI（6）

- [x] `freetype_text`：FreeType 字形图集、UTF-8 解码、多种字号 / 颜色 / 粗体 / 斜体 / 下划线 / 删除线（`data/fonts` 子模块）
- [x] `text_sdf`：FreeType SDF 字形、清晰缩放、填充与轮廓（`GlyphRenderMode::Sdf`）
- [x] `text_layout`：UTF-8 自动换行、左 / 中 / 右对齐，多文本块共享字形图集与 draw range
- [x] `text_3d`：世界空间文字与 billboard 文字，手工生成 3D 顶点网格
- [x] `ui_overlay`：2D 半透明面板、背景图、图标按钮与 FreeType 文字叠加
- [x] `debug_hud`：FPS / GPU 时间 / pass 时间 / draw / instance / pipeline 统计 HUD（复用 `FreeTypeText` + `runFrameLoop`）

#### 6.3 动画与 glTF（6）

- [x] `gltf_materials`：导入 glTF material / 纹理 / sampler、切线、alpha / double-sided，新增 `gltf_materials` 示例与契约测试
- [x] `gltf_scene`：保留 glTF 节点层级与局部变换，按节点绘制并动画
- [x] `skinned_animation`：glTF skin / 关键帧动画 + 内嵌 base color 贴图、三点光照、鼠标旋转与 `--model/--glb`
- [x] `morph_target`：3 个 target delta + animated weights 在 vertex shader 混合
- [x] `animation_blending`：两个动画片段归一化相位交叉淡入淡出
- [x] `instanced_skinning`：per-instance joint storage + GPU 顶点蒙皮 + 多实例

#### 6.4 后处理与效果（8）

- [x] `bloom`：HDR 亮度提取 + 9-tap 高斯分离模糊 + 合成 + HUD
- [x] `ssao`：深度重建 view-space 位置/法线 + 半球采样环境光遮蔽
- [x] `fxaa`：亮度边缘检测 + 方向模糊抗锯齿
- [x] `msaa`：2x 超采样场景 + resolve 到 swapchain
- [x] `depth_of_field`：线性深度 CoC + 螺旋采样景深模糊
- [x] `volumetric_fog`：深度感知高度雾 raymarch + 透射率合成
- [x] `gpu_particles`：compute 更新 storage particle buffer + indirect draw
- [x] `god_rays`：屏幕空间太阳径向模糊 + 亮度阈值

#### 6.5 场景与几何（7）

- [x] `terrain`：4x4 heightmap 分块，按距离选择 16/8/4 段 LOD
- [x] `water`：多层正弦波顶点位移、解析法线扰动、Fresnel 反射/深水混合
- [x] `planar_reflection`：镜像相机反射 pass + 屏幕空间反射贴图
- [x] `dynamic_cubemap`：6 面动态探针 pass + 反射球方向采样
- [x] `billboard`：实例化四边形 + 相机 right/up 朝向 + 圆形 alpha
- [x] `mesh_lod`：3 档球体 LOD 按相机距离切换
- [x] `geometry_gallery`：`makePrimitive` 统一接口创建 quad / cube / circle / sphere / cylinder / cone，并应用纹理

#### 6.6 渲染架构与工具（4）

- [x] `multiview`：3 viewport 同屏，1 次 instanced draw + `gl_ViewportIndex`
- [x] `headless_offscreen`：无窗口 headless renderer + 离屏纹理读回
- [x] `shader_hot_reload`：运行时 glslang 重编译 + pipeline 重建
- [x] `gpu_profiler`：分 pass GPU 时间 HUD + CSV 导出

#### 6.7 补充缺口（替换候选，不机械增加 64 目标）

- [x] `async_compute`：compute 与图形重叠，timeline semaphore / 多队列提交
- [x] `async_transfer`：独立 transfer queue、staging 上传与 fence / timeline 同步（当前示例覆盖 buffer 上传）
- [x] `descriptor_indexing`：bindless / descriptor indexing，能力门控与回退
- [x] `mouse_control`：鼠标拖拽旋转 cube、右键复位、滚轮缩放；`Window::mouseState()` 契约
- [x] `fullscreen_dpi`：全屏、DPI 缩放、resize / minimize 压力
- [x] `multi_window`：按需求跳过（本轮不处理）
- [x] `pipeline_cache`：pipeline cache 持久化、统计与失效
- [x] `render_diagnostics`：debug marker、pipeline statistics、GPU 错误诊断
- [x] `sample_smoke`：所有示例 `--frames 1` 注册为 CTest（label `requires_display;samples`）
- [x] `golden_image`：关键示例确定性渲染 + golden image 对比

> 实施时优先用这些条目替换 6.1–6.6 中重复度高或价值较低的场景，最终保持在 64 个左右；`sample_smoke` / `golden_image` 属于测试基础设施，不计入示例数。

**能力前置**：

- 文字：字体解析（stb_truetype / FreeType）、字形图集与字体度量。
- 光照：light 数据契约、shadow pass、HDR 资源与 tonemap。
- 动画：glTF animation / skin / morph 导入，joint buffer 与蒙皮材质契约。
- 后处理：全屏 pass 辅助、MSAA / HDR 资源格式与 resolve。
- 工具：headless / offscreen 后端与运行时 shader 重载接口。

### 7. Review 后续项（2026-11-15）

已处理：

- [x] `beginMultiPass` depth attachment 索引按 color → depth → external input 顺序修正
- [x] graph texture `array_layers > 1` 使用 `VK_IMAGE_VIEW_TYPE_2D_ARRAY`
- [x] `RenderGraph::execute` 使用 Renderer 的真实 `DeletionQueue`
- [x] `bindMaterial` 使用 material binding / push constant 深拷贝快照，避免 span 悬垂
- [x] descriptor cache 更新加互斥，避免多线程录制时共享 material 缓存竞争
- [x] 单参数 `bindMaterial` 输出一次性警告
- [x] `FrameContext` 生命周期文档化，`endFrame` 清空内部指针
- [x] `GpuCullPolicy::visible_indices` 语义注释
- [x] `Profile::Expert()` 空 Profile 说明
- [x] OBJ `VertexKeyHash` 将 -1 映射到独立值
- [x] `Renderer::createMaterial` 移除 `const_cast`
- [x] `beginFrame` 失败路径清空待提交 items
- [x] item transform barrier 覆盖 fragment shader
- [x] `beginMultiPass` 移除 `thread_local` depth reference

待处理：

- [x] 多线程录制仍共享 material 的 uniform slice；需要 per-recorder descriptor / uniform state
- [x] multi-pass framebuffer 按 swapchain image / signature 缓存，避免每帧创建
- [x] `MeshData::fromInterleaved*` 失败原因不可见，考虑返回 `Expected`
- [x] `beginMultiPass` render pass signature 加入 color / depth format
- [x] `VulkanComputePipeline` push constant size 可配置
- [x] `beginPass` / `SubpassDesc` 支持 load op（保留 attachment 内容）
- [x] `beginMultiPass` 多 color attachment / MRT
- [x] `GpuDrivenSubmitPolicy` 按 item 回退 instance buffer，而不是整帧回退
- [x] 统一 `RenderGraph::planBarriers` 与 backend `last_usage` 状态

### 8. UI 模块（2026-11-17）

> 设计见 `doc/11-LOOM-UI.md`；按 P0/P1 先落地骨架、值类型、widget 树、布局、样式与管理器。

- [x] P0：`LOOM_BUILD_UI`、`loom_ui` target、`include/loom_ext/ui`、`src/ext/ui`、`LOOM_UI_API`
- [x] P0：`UiTypes`（Vec2/Rect/Color/Transform2D/RoundedRectShape）、`UiEvent`、`UiPainter`、`UiFontKeys`
- [x] P0：内部 `NumberTween`、hex 颜色工具、`Predef` / `LOOM_UI_NONCOPYABLE`
- [x] P1：`UIWidget`（几何、状态机、hit-test、z-order、样式注入、hover/颜色过渡）
- [x] P1：`UILayout` / `UIBox` / `UIHBox` / `UIVBox` / `UIGridLayout` / `UIStackLayout` / `UIRelativeLayout` / `UIDock`
- [x] P1：`UIUnit` / `SizePolicy` / `UIWidgetStyle` / `Background` / `UIColors` / `UISizes` / `WidgetOutline`
- [x] P1：`UIManager` roots / focus / popup / active / 布局刷新 / 事件路由
- [x] P1：`ui_contract`（12 项：单位、Dock、几何、状态机、Box/Grid/Stack/Relative、hit-test、manager、Background）
- [x] P2：`UiRenderTarget` 顶点合批、按纹理/裁剪分桶、scissor、圆角矩形、1x1 白纹理
- [x] P2：`UiResourceRegistry`（纹理 key → `TextureHandle` + 像素尺寸；字体 key 预留）
- [x] P2：`ui.vert` / `ui.frag` 由 `loom_ui` 构建时编译；`LOOM_UI_SHADER_DIR` 注入
- [x] P2：`Background` 走 `UiPainter`；纹理/九宫格绘制；每纹理缓存 `Material`，避免录制期更新 descriptor
- [x] P2：`ui_overlay` 改用 `UiRenderTarget`（保留 `TextRenderer`），`sample_ui_overlay` 通过
- [x] P2：`UIPicture`（纹理 key/handle、fit/contain、size-follows-image、tint、shadow、hover transform）
- [x] P2：`UIPictureStyle`；`UIManager::setResourceRegistry` / `resourceRegistry`
- [x] P2：`ui_overlay` 的图标改为 `UIPicture` + `UIManager` 控件树
- [x] P3：`UiText`（FontAtlas 纹理、UTF-8、测量、字符换行、对齐、粗体/下划线/删除线）
- [x] P3：`UILabel`（文本、字号、颜色、对齐、换行、naturalSize/naturalSizeForWidth）
- [x] P3：`UIManager::setTextRenderer` / `textRenderer`；`ui_overlay` 文字改用 `UILabel`
- [x] P3：新增 `samples/ui_widgets`（`UIVBox` + `UIHBox` + `UIGridLayout` + `UIPicture` + `UILabel`）
- [x] P3：`UIPanel`（标题栏、body/title 背景、边框、内容区、auto-fit、拖动/clamp）
- [x] P3：`UIPanelStyle`；`UIManager` Panel 默认样式
- [x] P3：`UiInput::pollWindowEvents`（鼠标移动/按键/滚轮 → `UiEvent`）
- [x] P3：ui_widgets 使用 UIPanel + 可拖动面板 + 鼠标事件
- [x] P3：UIButtonStyle / UITextButton / UiSignal；ui_widgets 增加按钮与点击计数
- [x] P4：UIComboBox / UITabWidget / UIRichLabel / UIContextMenu
- [x] P5：UiTheme XML（tinyxml2）加载/保存/应用；data/ui/theme.xml 示例
- [x] P5：MaterialDesc stencil + CommandBuffer::setStencilReference + pipeline stencil state
- [x] P5：UiRenderTarget 圆角 stencil 裁剪（pushClipRounded），UI pass 使用 D24S8 深度/模板附件
- [x] P5：ui_widgets 加载主题、stencil 圆角裁剪演示
- [x] P5：Window 文本输入（GLFW char callback，UTF-32 textInput）+ UiInput TextEntered，支持基础 IME 提交
- [x] P4：字符输入、LineEdit/ComboBox、Toast、stencil/圆角裁剪
- [x] P5：DPI/resize（UiInput 按 contentScale 映射到 framebuffer；ui_overlay 跟随 resize）、golden image

### 9. 辅助库 ABI 与地球（2026-11-17）

- [x] `loom_scene` 使用 pimpl 隐藏 EnTT，实现迁入 `Scene.cpp`
- [x] `loom_text`：`FontAtlas` / `TextRenderer` 声明与实现拆分到 `Text.cpp`，导出宏生效；保留轻量值类型 inline
- [x] `loom_input` / `loom_anim` / `loom_effex`：非模板自由函数迁入 `.cpp`，补导出符号测试
- [x] `loom_manipulator`：`Manipulator` / `rayFromScreen` / `applyDelta` 实现迁入 `.cpp`
- [x] `loom_world`：`HeightField` 非模板方法、`buildTerrainChunk`、`World` 实现迁入 `.cpp`
- [x] `loom_world`：增加 cube-sphere 地球/地形生成与 tessellation-friendly 分块接口
- [x] `earth`：用 `loom_world` cube-sphere 替换普通 UV 球体，并集成 `loom_manipulator` 旋转/缩放
- [x] 为 `manipulator_demo` 增加 world / cube-sphere 选择示例，并更新 README

### 10. 接口评审后续（2026-11-18）

- [x] ADR-025：`CommandBuffer` 能力拆分与显式失败（Accepted）
- [x] `CommandBuffer` 核心方法纯虚化；compute / indirect / query / secondary 拆为可选能力接口
- [x] 删除静默空实现与 indirect 默认 stride；`bindInstanceBuffer` 显式传入 binding
- [x] `SubmitPolicy` 在 indirect 能力为空时回退 CPU 路径；samples / test fakes 已迁移
- [x] 补充 `CommandBuffer` 能力为空 / 非空的独立契约测试（当前由 Renderer / SubmitPolicy 覆盖）
- [x] §7.4 RenderGraph 后续：提取 `GraphValidator` / `PassExecutor` / `GraphDiagnostics`
- [x] §7.5 `text`：拆 `TextLayout` / `TextMeshBuilder`，修复 `FontAtlas::load` 重复调用
- [x] §7.5 `input`：拆 `ActionMap` 与 `ActionEvaluator`，引入 `InputSnapshot`
- [x] §7.5 `scene`：变换传播 / `RenderItem` 提取系统化，`setParent` 增加环检测
- [x] §7.5 `world`：按 `HeightField` / `TerrainMesh` / `CubeSphere` 拆头
- [x] §7.5 `manipulator`：拆 `HitTester` / `DragController`
- [x] §7.5 `import`：拆 `Gltf` 多头；导入错误域与核心 `Error` 分离
- [x] 提交 ADR-025 与 §7.4 / §7.5 相关改动

### 11. 剩余核心能力（待继续）

#### 11.1 `async_transfer`

- [x] `VulkanContext` 探测独立 transfer queue family；无独立队列时回退 graphics queue
- [x] device 创建同时请求 graphics / present / transfer 队列并暴露 `transferQueue()` / `transferQueueFamily()` / `supportsDedicatedTransfer()`
- [x] 新增 transfer 专用 command pool 与 submission 路径（fence / timeline 同步、复用等待）
- [x] `AllocatorPolicy` / VMA 路径支持 concurrent sharing，避免独立队列上传时的所有权转移
- [x] 异步上传 signal binary semaphore，下一次 graphics 提交作为 extra wait 建立跨队列 memory dependency
- [x] `LOOM_DISABLE_DEDICATED_TRANSFER_QUEUE` / `..._COMPUTE_QUEUE` 回退开关与契约测试
- [x] `Renderer` 暴露异步上传接口（staging buffer + transfer commands + 提交 token）
- [x] `async_transfer` 示例：后台上传缓冲区与纹理，图形队列同时渲染
- [x] 契约测试：独立 transfer queue 路径、回退路径、提交失败恢复

#### 11.2 `async_compute`

- [x] `VulkanContext` 探测 compute queue family；无独立队列时回退 graphics queue
- [x] 暴露 `computeQueue()` / `computeQueueFamily()` / `supportsDedicatedCompute()`
- [x] `Renderer` 支持 compute 提交与图形提交跨队列 semaphore / timeline 同步
- [x] `RenderGraph` / 提交策略支持异步 compute pass 与图形重叠（`PassBuilder::setComputeQueue` + binary semaphore）
- [x] `async_compute` 示例：compute 更新数据，图形 pass 消费，并展示重叠耗时
- [x] 契约测试：独立 compute queue、跨队列同步、回退路径

#### 11.3 `descriptor_indexing`

- [x] 启用 `VK_EXT_descriptor_indexing` feature（`runtimeDescriptorArray`、`descriptorBindingPartiallyBound`、`shaderSampledImageArrayNonUniformIndexing` 等）并做能力门控
- [x] `DeviceCapabilities::descriptor_indexing` 暴露支持情况
- [x] `MaterialDesc` / descriptor layout 支持 runtime descriptor array 或 bindless 纹理表
- [x] 逐元素 sampler（`ImageViewDesc::element_samplers`）与 storage image runtime array（`MaterialDesc::storage_images`）
- [x] UPDATE_AFTER_BIND layout/pool 能力门控与运行时 `Renderer::updateMaterialSamplers`
- [x] `async_compute --benchmark`：对比 graphics / compute queue 提交耗时
- [x] 回退路径：不支持时使用固定 descriptor array / 逐材质绑定
- [x] `descriptor_indexing` 示例：非均匀索引纹理数组
- [x] 契约测试：能力门控、绑定与回退

#### 11.4 `golden_image`

- [x] 确定性 headless 渲染场景（固定相机、固定时间、固定资源）
- [x] 基准图像资产与容差比较工具（像素差异、最大误差、失败输出）
- [x] CTest 集成：`headless_offscreen` / `async_transfer` / `descriptor_indexing` / `ui_golden` 的 golden image 测试
- [x] 平台/驱动差异处理（容差、可选跳过、参考图更新流程）

## 阻塞项

- [x] LegacyRenderPass 回退：不支持 dynamic rendering 时 `VulkanGraphBackend` / `VulkanPipelineCache` 自动改用 render pass + framebuffer；可用 `LOOM_FORCE_LEGACY_RENDER_PASS=1` 验证
- [x] CMake 从 Vulkan SDK 找到 VMA（`D:\vullkan-sdk\Include\vma`），并编译 `loom_vma_impl`
- [x] `RefCountLifetimePolicy`：新增 `retain` / `release` 与引用计数策略、契约测试
- [x] `Texture` / `Buffer` 保持单所有者；`RefCountLifetimePolicy` 保留但不接入图形资源（ADR-023）
- [x] GLFW vendored 静态库的 `LNK4098` 运行时库警告（Debug 下对 GLFW 目标加 `/NODEFAULTLIB:MSVCRT`）

### 12. 主库审查问题（2026-11-21）

> 来源：对 `loom` 主库 API / Renderer / RenderGraph / Vulkan 后端 / 资源策略的静态审查。按风险排序，逐项修复并补契约测试。

#### P0 正确性

- [x] 描述符模型：改为按绑定变体缓存不可变 descriptor set（key 覆盖 image/sampler/storage/texel），不再录制期原地更新；同材质多纹理/多 pass 各自绑定正确；新增 `SharedMaterialKeepsPerDrawTextureBindings` 回归测试（`VulkanMaterial.cpp`、`VulkanCommandBuffer.cpp`）
- [x] uniform 切片环：按帧槽分区（`kMaterialFrameSlots`），每个槽独立 cursor；缓冲区扩为 `kUniformBufferSlices * kMaterialFrameSlots`，跨帧复用前由 fence 等待保证安全（`VulkanMaterial.cpp`、`VulkanCommandBuffer.cpp`、`VulkanContext`）
- [x] 延迟删除按 GPU 完成推进：复用帧槽前等待 fence/timeline 后更新 `completed_retire_value`，`collectGarbage` 使用该 watermark；新增 `DeferredDeletionWaitsForFrameCompletion` 测试（`Renderer.cpp`）
- [x] 移除资源销毁回调中的 `vkDeviceWaitIdle`：`Mesh` / `Material` 禁用 move 赋值以避免绕过删除队列；异步 buffer/texture 在销毁时等待其上传 token；其余销毁（mesh/buffer/texture/material/buffer view/query pool/recorded commands/pipeline cache）依赖已完成帧 watermark（`RendererResourceService.cpp`、`TextureService.cpp`、`VulkanMaterial.cpp`、`VulkanPipelineCache.cpp`）
- [x] 异步 compute 依赖：graph 资源改为在 graphics/compute/transfer 队列族间 concurrent sharing；`GraphValidator` 拒绝“async 依赖同帧 graphics 输出”（要求改用上一帧数据），保留 async→graphics 单向同步；新增正/反两个编译期测试（`VulkanGraphBackend.cpp`、`GraphValidator.cpp`）
- [x] 多 subpass 生命周期：`beginMultiPass` 不再在录制期销毁 render pass/framebuffer；改为按“格式 + load op + subpass 拓扑”缓存多套 render pass，帧内不同签名的 multi pass 共存；swapchain 重建只重建 framebuffer 并先等待 idle；新增 `MultipleMultiSubpassPassesCoexistInFrame` 测试（`VulkanGraphBackend.cpp`）
- [x] `FrameContext` 有效性：新增 `isValid()` / `operator bool`；`finalizeFrame` 重置全部字段；`samples/common/FrameLoop.h` 跳过无效帧；新增无效状态与帧后失效测试（`FrameContext.h/.cpp`、`Renderer.cpp`）
- [x] `writeStorage()` 参与依赖图与环检测（`GraphValidator.cpp`、`GraphDiagnostics.cpp`）；新增“读者先声明”顺序测试
- [x] 屏障规划补齐 WAW/RAW/WAR：跟踪每个资源的 read/write access，即使 usage/layout 不变，写后读/写、读后写也生成屏障；新增 `ShaderReadWrite`（`readWrite()`）用法；新增 WAW 与 read-write 升级测试（`GraphInternal.h`、`RenderGraphBackend.h`、`VulkanGraphBackend.cpp`）
- [x] 失败路径恢复：acquire 后失败替换 `image_available_` 并请求重建；`endFrame` 通过 `submitted` 区分提交/呈现失败，提交失败用空提交重新 signal fence；新 swapchain 创建后失败会丢弃 retired 旧 swapchain；acquire `SUBOPTIMAL` 请求重建；`recreate()` 返回是否真正重建（避免无意义 `onSwapchainRecreated`）（`VulkanContext.cpp`、`Renderer.cpp`）
- [x] runtime descriptor array 回退：根据设备能力校验 `setTextures`/`setStorageImages` 数量；非 runtime 存储图只允许 1 张；修正 input attachment 的 binding flags 对齐（`VulkanMaterial.cpp`、`Material.cpp`）

#### P1 设计债 / 性能

- [ ] `BackendPolicy` 实际无效（真正选择靠 `LOOM_FORCE_LEGACY_RENDER_PASS`）；`PresentPolicy::resolveMode()/frameRateLimit()` 未使用
- [ ] `Manual`/`Auto` lifetime 行为相同，`RefCount` 对资源不可达；`LifetimeTokenTracker` / `CommandPoolPolicy::pools_` 无锁
- [ ] `setAllocatorPolicy` 默认 VMA 下永久拒绝，实际不可用
- [x] `updateMaterialSamplers` 与 `bindMaterial` 通过 `materialBindMutex()` 串行化；sampler 变更通过绑定变体 key 生成新 descriptor set
- [ ] `Material::bindings()/pushConstantData()` 返回锁外 span，易悬垂
- [ ] `PassBuilder` 可拷贝但指向栈上 state，回调外使用即悬垂
- [ ] `MeshData` / `builtin::meshes` 失败静默返回空网格，无法区分失败
- [ ] 外部资源无法入图；单 pass 多 color 只取第一个；`writeSwapchain` 覆盖 `write(texture)`；`setSubpasses` 分支跳过 callback/draws
- [ ] 纹理传输/回读假定源纹理在 `SHADER_READ_ONLY_OPTIMAL`；对刚作为颜色附件的 graph texture 调用 `readTexture` 会触发 layout 校验错误（`TextureService.cpp`）
- [ ] 性能：每个资源销毁/回读 `vkDeviceWaitIdle`；`gpu_resources` 弱引用表只增不减；每 bind 堆分配 + 全局互斥
- [ ] 错误吞掉：`RenderGraph::compile()` 返回 bool、`execute()` 返回 void，失败仅 `fprintf` 且仍 present
- [x] `RenderGraph::setRequireSwapchain()` 变更后未失效编译；`GraphDiagnostics` 的 `present` 改为按实际 swapchain pass 输出

#### 测试缺口

- [ ] 同材质多纹理 / 多 pass、>1024 次 uniform 绑定
- [ ] 真实 GPU timeline 释放、graphics→compute 同帧依赖、存储写排序
- [ ] swapchain/acquire/submit 失败恢复路径
- [ ] runtime-array 关闭时多纹理、sampler 热更新生效
- [ ] 并发 bind/updateMaterialSamplers、多线程命令池
- [ ] `DeletionQueue` 析构 / re-entrant / 顺序
- [ ] `PassBuilder` 生命周期、`FrameContext` 帧后使用
