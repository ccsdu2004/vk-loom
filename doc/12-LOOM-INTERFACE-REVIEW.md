# 12. Loom 接口与实现 OOP 评审

> 本文档评审 `include/loom`、`include/loom_ext` 公开接口及其在 `src/` 中的实现，重点检查模块、类、函数是否满足“单一职责”。本文档是评审记录，不是公开契约；公开 API 仍以 `07-LOOM-DATA-CONTRACTS.md` 为准，库边界以 `10-LOOM-LIBRARY-STRUCTURE.md` 为准，命名与 pimpl 规则以 `09-LOOM-CODING-STYLE.md` 为准。
>
> 评审基于 2026-11-17 的工作区。接口可能继续演进；本文按符号名讨论，不依赖行号。

> **现状同步（2026-11-26）**：§3.3、§4.6、§7.5 已按当前实现更新完成项；仍保留的事项以各节“后续”描述为准。已完成 `loom-text` 单一公开头与 `TextPainter`/`TextDraw`、`loom-input` 的 `InputSnapshot`/`ActionEvaluator` 拆分、`loom-scene` 环检测/脏变换/可见性缓存、`loom-animation` importer adapter 与 sample 复用、`loom-manipulator` OSG 风格重构，以及 `loom-geometry`/`loom-importer` 接口收敛。

------

## 1. 评审范围与判定口径

### 1.1 范围

| 范围 | 主要文件 | 关注点 |
| --- | --- | --- |
| 核心门面 | `Renderer.h`、`RenderGraph.h`、`PassBuilder.h` | 一个类是否承担了多个变化原因 |
| 核心资源 | `ResourceHandle.h`、`Mesh.h`、`Material.h`、`BufferView.h`、`QueryPool.h`、`RecordedCommands.h` | 所有权、封装、生命周期 |
| 数据契约 | `MeshData.h`、`RenderItem.h`、`Camera.h`、`BoundingBox.h`、`FrameContext.h` | 值语义、职责是否过宽 |
| 策略 | `policy/*.h` | 接口隔离、可替换性、是否真正被使用 |
| 核心内部 | `internal/*.h` | 实现细节是否泄漏到公开头文件 |
| 导入 | `import/*.h` | 格式解析是否与核心职责混淆 |
| 辅助库 | `loom_ext/*` | 扩展类是否符合“一个模块一个能力” |

### 1.2 判定原则

| 原则 | 本项目的判定标准 | 违反信号 |
| --- | --- | --- |
| 单一职责（SRP） | 一个模块、类、函数只有一个“变化原因”；模块级以核心/辅助库边界衡量 | 改一个功能要动多个无关类；一个类同时做资源、帧循环、策略初始化、文件 IO |
| 开闭原则（OCP） | 新增策略、后端、格式时，不改 `Renderer` / `RenderGraph` 等高层 | 按 `name()` 字符串分支、按具体类型 `dynamic_cast` 分支 |
| 里氏替换（LSP） | 任何实现都能兑现接口承诺；失败要显式报告 | 可选方法默认空实现、正常路径返回 `NotImplemented`、接口声明了实现不支持的语义 |
| 接口隔离（ISP） | 使用者只依赖自己用到的方法和头文件 | 胖接口、胖描述结构、所有功能塞进一个聚合头 |
| 依赖倒置（DIP） | 高层依赖抽象，低层实现抽象；核心不感知领域/格式 | 高层代码依赖具体政策类的初始化细节；核心错误码写入导入域语义 |
| 封装 | 不变量由类自己维护；外部不能伪造资源状态 | 公开 `setNativeHandle` / `setDestroy`；公开内部快照结构 |
| RAII / 所有权 | 资源生命周期由所有者或明确的所有权角色管理 | 双重清理路径；所有者比 `Renderer` 活得久时静默泄漏 |
| 组合优于继承 | 用策略、组合、值类型扩展能力 | 用继承表达配置；用巨大基类承载所有能力 |

### 1.3 严重级别

| 级别 | 含义 | 处理建议 |
| --- | --- | --- |
| P0 | 影响扩展或正确性，后续功能会被迫继续堆在同一个类/接口上 | 下一个可交付切片前处理 |
| P1 | 明显增加维护成本，但可通过局部改动缓解 | 与相关模块一起重构 |
| P2 | 头文件卫生、命名、注释、冗余 API 等 | 随手修，不单独排期 |

------

## 2. 总体结论

### 2.1 做得好的部分

1. **核心/辅助库边界方向正确**：核心只提供渲染机制，`loom::scene`、`loom::world`、`loom::text`、`loom::input`、`loom::anim` 等通过 `include/loom_ext` 隔离，符合 `10-LOOM-LIBRARY-STRUCTURE.md` 的 R1、R2、R10。
2. **所有权角色清晰**：`OwnedResource` / `ResourceView` / `BorrowedResource` / `SharedResource` 把所有权语义放进了类型系统，符合 ADR-004、ADR-012、ADR-023 的方向。
3. **策略按关注点拆分**：Sync、Lifetime、Submit、Backend、Allocator、Cull、CommandPool、Present 各自成接口，并由 `create*Policy()` 工厂隐藏实现，符合 ADR-020。
4. **pimpl 使用克制**：长期门面/资源类使用 `Impl`，每帧上下文使用非拥有指针，符合 ADR-019；没有为了“面向对象”而给所有类加虚接口。
5. **场景到渲染的解耦正确**：核心只接收扁平 `RenderItem`，场景层级、双精度坐标和 RTC 转换留在辅助库，符合 R4、R5。
6. **逃生舱只有一个**：`EscapeHatch` 统一暴露原生命令缓冲和设备，避免在核心公开 API 中散布 Vulkan 类型。

### 2.2 主要风险

1. **`Renderer` 是事实上的 God Facade**：设备初始化、资源创建、纹理 IO、策略切换、帧循环、默认相机、默认前向 pass、GPU 计时、测试钩子全部在一个类里。单看实现可以工作，但它有 8 个以上变化原因。
2. **策略抽象被具体实现反向控制**：`Renderer` 通过 `name()` 字符串和内部 `asVulkan*Policy` `dynamic_cast` 识别具体策略，新增策略仍需修改高层。这违反 OCP/DIP，也让“策略可替换”停留在表面。
3. **`CommandBuffer` 是胖接口且允许静默空实现**：compute、indirect、query、secondary、debug、viewport/scissor 全在一个接口里，多个方法默认什么都不做；调用方无法区分“后端支持但没写”和“后端不支持”。这同时违反 ISP 和 LSP。
4. **生命周期存在两套机制**：`OwnedResource` 走 `ResourceManager` / `DeletionQueue`，`LifetimePolicy` 另有 `acquire` / `retire` / `collectGarbage`；但 `Renderer` 基本只调用 `collectGarbage`。策略接口承诺与实际使用不一致。
5. **内部头文件被当作公开头文件安装**：`include/loom/internal/*` 暴露了 `void*` GPU 快照、`ResourceFactory`、backend 接口等实现细节，削弱了 pimpl 和封装带来的隔离。
6. **描述结构过宽**：`MaterialDesc`、`Material::Binding`、`GltfSceneData` 等把多个能力塞进一个聚合体，容易产生非法组合和后续兼容负担。
7. **辅助库内聚度不均**：`anim`、`effex` 基本单一；`text`、`scene`、`input`、`world`、`manipulator` 都有不同程度的“一个类做多件事”。

### 2.3 模块评分

评分含义：A = 职责清楚、扩展成本低；B = 方向正确但有局部耦合；C = 多个变化原因，需要拆分；D = 已成为后续开发的阻塞点。

| 范围 | 评分 | 主要原因 |
| --- | --- | --- |
| 值类型/数据契约 | A | `MeshData`、`RenderItem`、`BoundingBox`、`Camera` 等保持值语义，没有引入继承 |
| 所有权/删除队列 | B+ | 角色清楚；但 `ResourceView` 可绑定临时所有者，且 `Renderer` 先于资源所有者销毁时会静默泄漏 |
| 策略接口 | B- | 接口按关注点拆分；但存在死方法、名称判定和 Vulkan 专用初始化下探 |
| `Renderer` | D | 资源工厂、帧循环、策略管理器、纹理 IO、诊断器混合 |
| `RenderGraph` / `PassBuilder` | C | 依赖分析、屏障、资源创建、提交策略、诊断导出一体 |
| `CommandBuffer` | C- | 胖接口 + 默认空实现，失败不可见 |
| `Material` | B- | 绑定集内聚；但描述、绑定快照、pipeline 句柄混在一起，且存在冗余访问路径 |
| `internal/*` | D | 实现结构公开，封装边界被穿透 |
| `import` | B- | Obj/Ktx/Image 拆分合理；`Gltf` 一头多能，且核心错误码混入导入语义 |
| `loom_ext` | B- ~ C+ | `anim`/`effex` 较好；`text`、`input`、`scene`、`world`、`manipulator` 有拆分空间 |

------

## 3. 模块级职责评审

### 3.1 核心模块

| 模块 | 当前职责 | 应当承担的单一职责 | 结论 |
| --- | --- | --- | --- |
| `Loom.h` | 聚合核心公开头 | 只做聚合，不引入辅助库 | 合格 |
| `Predef.h` | 集中前向声明 | 只做声明，不放定义 | 合格 |
| `Renderer` | 设备、资源、帧、策略、诊断、默认 pass | “渲染器门面”，只编排服务 | 超载 |
| `RenderGraph` | 拓扑、屏障、资源、执行、提交、导出 | “编译并执行 pass 图” | 超载 |
| `PassBuilder` | 资源声明、依赖声明、提交、相机、回调 | “声明一个 pass” | 偏宽 |
| `CommandBuffer` | 绘制、计算、查询、间接、调试、原生访问 | “命令录制能力” | 过宽 |
| `Material` | 绑定值、描述符、pipeline、GPU 快照 | “材质绑定集” | 偏宽但可接受 |
| `MeshData` | 顶点/索引/布局/包围盒/校验 | “网格 CPU 数据” | 合格 |
| `RenderItem` | 一次提交所需数据 | “扁平渲染项” | 合格 |
| `ResourceHandle` | 所有权包装、视图、删除回调 | “资源所有权表达” | 合格，边界需收紧 |
| `DeletionQueue` | 延迟删除 | “按时间线延迟删除” | 合格 |
| `EscapeHatch` | 原生句柄 | “唯一逃生舱” | 合格 |

### 3.2 头文件依赖与职责错位

1. **`TextureFormat`、`TextureDesc`、`DepthFormat`、`DepthDesc`、`BufferDesc` 定义在 `PassBuilder.h`。**
   这迫使 `Material.h`、`BufferView.h`、`import/Image.h` 为了一个数据枚举而包含整个 pass 构建接口。结果是“材质/纹理描述”反向依赖“渲染图 pass”，既增加编译耦合，也让客户端误以为必须使用 `PassBuilder`。
   建议：新增 `ResourceDesc.h`（或 `TextureDesc.h`）承载这些值类型，`PassBuilder.h`、`Material.h`、`BufferView.h`、`import/Image.h` 从它包含；`PassBuilder` 只保留 pass 相关类型。

2. **`include/loom/internal/*` 是公开目录。**
   `ResourceFactory.h`、`RenderGraphBackend.h`、`GpuDriven.h`、`Buffer.h`、`Texture.h` 等包含 `void*` 原生句柄、GPU 快照、`std::function` 销毁器、backend 虚接口。它们不应出现在安装/公开 include 路径中，否则客户端可以绕过 `Renderer` 直接依赖实现布局。
   建议：把这些头移到 `src/internal/` 或 `src/device/`，只在实现和测试内部包含；公开头只保留前向声明。

3. **`Error.h` 包含导入域错误码。**
   `MeshFileNotFound`、`MeshImportFailed`、`TextureFileNotFound`、`TextureImportFailed` 属于辅助库 `loom-importer` 的语义，却写在核心 `Error::Code` 中。核心因此"知道"导入格式的存在，违反 R1/R7 的边界方向。
   建议：核心保留与渲染机制相关的错误码；导入错误使用独立的辅助错误码/错误域，或在 `Error` 中增加可扩展的 `domain` 字段，避免每次新增辅助库都修改核心枚举。

4. **`Pipeline.h` 是空类。**
   `ResourceHandle.h` 导出了 `PipelineOwner` / `PipelineHandle`，但 `Pipeline` 没有任何方法或可观察状态。它既不能查询有效性，也不能取得原生句柄，属于“为了别名而存在”的空抽象。
   建议：要么补一个最小不透明契约（名称、有效性、原生句柄），要么在真正需要前从公开 API 移除，避免误导使用者。

5. **`loom_ext` 头文件大量包含 `Loom.h`。**
   `text/Text.h`、`effex/PostProcess.h` 等包含整个核心聚合头，只为使用少数类型。辅助库依赖核心没问题，但应只包含实际需要的核心头（`Renderer.h`、`CommandBuffer.h`、`MeshData.h` 等），减少编译耦合，也更符合接口隔离。
   `Export.h` 把多个模块的导出宏放在一个文件里，当前可接受；如果模块继续增多，可以按模块拆分或生成。

### 3.3 辅助库

| 模块 | 单一职责判断 | 主要问题 | 建议 |
| --- | --- | --- | --- |
| `loom-effex` | 较好 | `fullscreenQuad`/`createFullscreenMesh` 与 sampler 预设是两组小能力，但同属后处理基础 | 保持；扩展后再拆头 |
| `loom-animation` | 较好 | 已改为 `AnimationClip` / `AnimationPose` / `AnimationSampler` / `AnimationPlayer` 类接口，职责清楚；错误契约由 `validate` + `Expected` 提供 | 已完成 importer adapter 与 sample 复用；后续状态机/混合树 |
| `loom-input` | 较好（部分） | 已拆分 `InputSnapshot` 与 `ActionEvaluator`；`ActionMap` 仍是绑定容器，`addAction` 返回可被后续插入失效的引用，导出类仍把 `std::vector` 放在头文件里 | 后续返回稳定 ID、考虑 pimpl；手柄扩展前保持快照/求值分离 |
| `loom-scene` | 较好 | `Scene` 已补 `Expected` 父子错误、children/accessor、可见性继承、`RenderItemFilter`、销毁 detach、环检测、脏变换增量更新、child 邻接与 effective visibility 缓存 | 后续可做按需子树调度策略、并行变换更新与 bounds culling；明确 `extractRenderItems` 的 append 语义 |
| `loom-text` | 偏宽 | `FontAtlas::load` 同时做 FreeType 初始化、字体打开、图集分配、字形栅格化、预加载；`TextRenderer` 同时做布局、顶点生成、GPU 上传、绘制 | 拆出纯 CPU 的 `TextLayout`/`GlyphAtlasBuilder` 与 GPU 侧的 `TextRenderer`；`load` 需要可重复调用和失败清理 |
| `loom-world` | 偏宽 | `Terrain.h` 同时包含高度场、地形分块、立方球、patch mesh 四组能力；`World` 同时持有高度场和场景并转发提取 | 按 `HeightField`、`TerrainMesh`、`CubeSphere` 拆头；`World` 作为组合门面可以保留，但不要继续加职责 |
| `loom-manipulator` | 较好 | 已改为 OSG 风格 `MotionCommand`/`Constraint`/`Dragger`/`CompositeDragger` + camera manipulator + `GizmoRenderer`；旧 `Manipulator`/`ManipulatorMode` 已移除 | 后续补约束注册表、更多 dragger 与 gizmo 样式 |
| `loom-importer` | 偏差 | `Gltf.h` 同时提供简单网格导入、材质场景导入、节点场景图导入，且两套场景数据重复字段 | 按 `GltfMesh` / `GltfScene` / `GltfSceneGraph` 拆头，或共享一个 `GltfAsset` 组合结构 |

------

## 4. 类与对象职责评审

### 4.1 `Renderer`

`Renderer` 当前的职责至少包括：

1. 创建/持有 `VulkanContext`，查询设备能力；
2. 创建 query pool、初始化时间戳；
3. 初始化 allocator、sync、command pool、backend、pipeline cache、GPU-driven backend；
4. 创建/销毁 Mesh、Material、Texture、Buffer、BufferView、QueryPool、RecordedCommands；
5. 纹理上传、复制、blit、清空、回读、保存 PPM；
6. 帧循环：swapchain 重建、命令池、同步、采集图像、帧参数、命令缓冲；
7. endFrame：剔除、间接绘制、per-item transform、屏障、计时、图编译/执行、present、提交、垃圾回收；
8. 策略切换与组合校验；
9. 默认相机、默认前向 pass；
10. 诊断（GPU 时间、pass 时间、capabilities）；
11. 测试钩子（5 个 friend 函数）。

这不是一个“变化原因”能覆盖的类。它更像一个装配好的运行时对象，适合作为门面，但应把实现委托给更小的服务对象：

| 建议拆出的服务 | 职责 | 迁移方式 |
| --- | --- | --- |
| `DeviceService` / `Device` | 设备、能力、allocator、sync、command pool 初始化 | `Impl` 内部组合，不改变公开 `Renderer` 门面 |
| `ResourceService` | Mesh/Material/Texture/Buffer/View/QueryPool/RecordedCommands 创建 | `Renderer` 方法转发 |
| `TextureTransferService` | blit/copy/clear/read/save | 与资源创建分离；PPM 写入移到调试工具 |
| `FrameLoop` | begin/end、swapchain、提交、present、回收 | `Renderer` 只保留薄编排 |
| `PolicyManager` | 8 个策略的替换、校验、生命周期钩子 | 替代 8 个近乎重复的 `set*Policy` |
| `Diagnostics` | GPU 时间、pass 时间、capabilities 快照 | 只读查询 |
| `DefaultSceneBootstrap` | 默认相机、默认 forward pass | 从 `create` 中移出，避免隐式行为 |

具体问题：

- **`create` 与 `createHeadless` 重复初始化序列**：设备、时间戳 pool、allocator 绑定、默认相机、sync/command pool 初始化、backend、pipeline cache、GPU-driven、graph、capabilities 在两个函数中各写一遍。应提取 `initializeCommon` / `createImpl`，减少“改一处忘另一处”。
- **`create` 自动添加并编译默认 forward pass**：调用者可能想完全自定义图，却被迫先接受一个 `forward` pass。建议提供显式 `Profile::Simple` 对应的 `createDefault`，或在文档中把自动 forward pass 写成明确契约。
- **`beginFrame` 与 `endFrame` 过长**：`beginFrame` 同时处理 swapchain 重建、slot 等待、命令池重置/获取、图像采集、时间戳回读、同步对象创建、默认相机更新、命令缓冲创建、retire value 递增、帧状态填充；`endFrame` 同时处理剔除、间接绘制、transform 缓冲、原生屏障、计时 query、图编译/执行、present、提交、异常恢复、垃圾回收。建议按“准备 / 录制 / 提交 / 收尾”拆分。
- **纹理 IO 放在 `Renderer`**：`saveTexture` 直接把 RGBA8 写成 PPM，这是调试/导出工具的职责，不是渲染器核心。`createTexture` 与 `copyTexture` 重复创建 image view 和 destroy lambda，应共用 `makeTextureResource`。
- **`set*Policy` 八个方法高度重复**：每个都做空实现检查、mid-frame 检查、交换、`validateProfile`、失败回滚；其中 `setSyncPolicy`、`setAllocatorPolicy`、`setCullPolicy`、`setCommandPoolPolicy` 还下探 Vulkan 具体策略。应提取 `replacePolicy` 模板/辅助，并把“策略生命周期”放回策略接口或适配层。
- **测试钩子靠 friend**：`rendererGpuDrivenBackend`、`rendererWaitIdle`、`rendererPolicyAllocationCount`、`rendererGpuAllocatorActive`、`rendererSupportsDrawIndirectFirstInstance` 都声明在公开 `Renderer.h` 并成为 friend。建议移到内部测试支持头，或收敛成显式的只读诊断接口。
- **`graph()` 暴露整个 `RenderGraph`**：作为逃生舱可以保留，但应在文档中明确它允许客户端修改图、重新编译；如果只想读取，提供 const 视图或诊断接口。

### 4.2 `RenderGraph` 与 `PassBuilder`

`RenderGraph` 的职责包括：pass 注册、资源创建、依赖分析、拓扑排序、屏障规划、backend 资源创建、执行、计时回调、GPU-driven 提交状态、swapchain 约束、DOT/JSON 导出。虽然 `Impl` 已经把 `planBarriers`、`prepareBackendResources` 等私有方法拆出，但公开类仍是多个变化原因。

`PassBuilder` 的职责包括：创建纹理/深度/缓冲、声明读/写/读写、声明 input attachment、写 swapchain、设置 load op、声明 subpass、提交 items、设置相机、设置回调。它同时是“资源工厂 + 依赖声明器 + pass 配置器 + 提交策略入口”。

建议：

1. **把每帧提交状态从图中移出**：`setIndirectDraw`、`setItemTransforms`、`setSubmitCapabilities` 是“这一帧如何提交”的状态，不是图拓扑。应由 `FrameContext` / `SubmitContext` / `FrameSubmitState` 携带，`RenderGraph::execute` 只消费。
2. **拆分 `RenderGraph::execute`**：把“资源屏障”“附件解析”“subpass 开始/结束”“pass 回调”“submit policy 调用”“计时”拆成执行器步骤；当前内联逻辑太多，新增一种 pass 形态会继续膨胀。
3. **导出逻辑独立**：`exportDot` / `exportJson` 是诊断能力，可放到 `RenderGraphDiagnostics` 或自由函数，避免图类依赖字符串格式化。
4. **`compile` 的错误契约统一**：当前返回 `bool` + stderr，符合文档对“定义期错误”的约定，但调用方无法程序化获取失败原因。若需要工具化诊断，返回 `Expected<void, Error>` 或提供 `lastError()`；若保持 `bool`，应在契约中明确。
5. **`PassBuilder` 分段**：至少把“资源声明”和“执行配置（callback/camera/submitItems）”分开；`submitItems` 是提交策略概念，不应和 `createTexture` 出现在同一层。

### 4.3 `CommandBuffer`

`CommandBuffer` 把以下能力放进一个接口：

- 顶点/索引/实例缓冲绑定；
- material / compute material 绑定；
- 直接/索引/实例/间接绘制；
- compute dispatch；
- secondary command buffer 执行；
- query reset/begin/end；
- viewport/scissor；
- debug marker；
- `EscapeHatch`。

其中 `bindInstanceBuffer`、`bindComputeMaterial`、`dispatch`、`drawIndexedIndirect`、`drawIndirect`、`executeCommands`、`resetQueryPool`、`beginQuery`、`endQuery`、`setViewports`、`setScissors` 等有默认空实现或默认回退。这个设计的问题是：

- **LSP**：派生类可以“实现”接口但什么都不做，调用方无法知道命令被丢弃；
- **ISP**：只做简单绘制的测试 fake 也被迫面对 compute/query/indirect 的概念；
- **可调试性**：静默失败比编译错误更难定位；
- **后端泄漏**：`drawIndexedIndirect` 的 `stride = 20`、`drawIndirect` 的 `stride = 16` 是 Vulkan 命令布局，出现在核心抽象上。

建议二选一：

1. **能力拆分**：`CommandRecorder`（绑定、绘制、viewport/scissor）、`ComputeCommands`、`QueryCommands`、`IndirectCommands`、`DebugCommands`、`NativeAccess`；由 `CommandBuffer` 暴露 `compute()` / `queries()` 等子接口，不支持时返回空/显式错误。
2. **保留单接口但拒绝静默**：所有方法改为纯虚，或返回 `Expected<void, Error>`；测试用 `NullCommandBuffer` 显式实现；增加 `capabilities()` 查询，让调用方在录制前判断。

同时应移除 `bindInstanceBuffer` 中“绑定编号固定为 1”的隐式约定，改为显式参数或由 `MaterialDesc::instance_layout` 统一表达；间接命令的 stride 应由类型化命令结构或后端提供，而不是默认魔数。

### 4.4 `Material` 与描述结构

`Material` 的绑定更新接口（`setTexture`、`setTextures`、`setUniform`、`setStorage`、`setBufferView`、`setInputAttachment`、`setPushConstants`）职责清楚，校验也比较完整。主要问题在描述结构和访问路径：

1. **`MaterialDesc` 是“材质 + 管线 + 描述符 + 实例布局 + 计算模式”的大聚合**。`vertex_shader`/`fragment_shader` 与 `compute_shader` 可以同时出现；`input_attachments` 只对 legacy pass 有意义；`item_transform_buffer_binding`、`instance_layout` 是提交约定。建议至少分组为 `ShaderDesc`、`DescriptorLayoutDesc`、`PipelineStateDesc`、`InstanceStreamDesc`，或者提供 `validate()` 明确非法组合。
2. **`Material::Binding` 是“胖结构 + 合法组合靠约定”**：`resource`、`uniform_data`、`textures`、`buffer_view`、`input_attachment` 只有部分字段对某一 binding 有意义。建议改成 `std::variant<UniformBinding, TextureBinding, StorageBinding, TexelBinding, InputAttachmentBinding>`，让非法状态不可表示。
3. **`bindings()` 与 `bindingSnapshot()` 重复**：前者返回内部 span，后者返回深拷贝 vector；两者都有存在理由（性能 vs 后端安全），但应在契约中写清楚生命周期与线程约束，否则调用方容易误用。若后端只需要 snapshot，可以只保留一个后端面向的接口。
4. **`PipelineHandle pipeline()` 暴露了一个空类句柄**：与 3.2 的 `Pipeline` 问题相同；要么补契约，要么移除。
5. **ADR-017 的“Material 绑定 pipeline”是已接受决策**，不建议为了 SRP 强行拆成 `Material` + `Pipeline` 两个公开对象；但可以把 pipeline 的创建/缓存细节继续留在 backend，`Material` 只保留不透明句柄。

### 4.5 `ResourceHandle`、生命周期与封装

`ResourceHandle` 的所有权模型方向正确，但存在几个边界问题：

1. **`ResourceView` 可以绑定临时所有者**：构造函数接收 `const OwnedResource<T>&`，因此 `ResourceView<T>(OwnedResource<T>{})` 可以编译，视图会指向即将销毁的对象。建议删除/禁用右值重载，或引入 `borrow()` 命名并限制生命周期。
2. **`Renderer` 先于资源所有者销毁时可能泄漏**：`OwnedResource` 的删除器通过 `weak_ptr<ResourceManager>` 投递到 `DeletionQueue`；如果 `ResourceManager` 已销毁，`retireResource` 直接返回，`delete handle` 不会执行。`Renderer` 的析构还会主动处理 GPU 资源，但没有覆盖用户仍持有的 `OwnedResource`。建议：删除器自带对象析构（GPU 销毁仍可弱引用），或在 `ResourceManager` 失效时同步执行 `delete`；至少要在契约中明确“资源所有者必须先于 Renderer 销毁”。
3. **公开资源类的可变钩子过多**：`QueryPool`、`BufferView`、`RecordedCommands` 公开 `setType` / `setCount` / `setFormat` / `setNativeHandle` / `setDestroy`；`Buffer`、`Texture` 也在公开头文件里提供同类方法。这些是框架装配钩子，不是用户 API。建议改为 `private` + `friend detail::ResourceFactory`，或移到内部头文件。
4. **`ResourceHandle` 变体只覆盖 Texture/Buffer**：`Material::Binding` 无法表达 Mesh/Material/BufferView；目前靠 `buffer_view` 单独字段补位。建议 binding 使用专门的强类型变体，而不是一个变体 + 多个可选字段。
5. **两套清理路径**：`OwnedResource` 的 deleter、`Buffer`/`Texture` 内部的 `destroy_`、`GpuResourceLifetime`、`Renderer::Impl` 析构、`ResourceManager` 析构都可能触发销毁。路径虽能工作，但违反“单一所有权/单一清理入口”。建议明确一层为唯一入口，其余只做转发，并在析构中避免逐个 `waitIdle`。

### 4.6 辅助库类

**`FontAtlas` / `TextRenderer`**

- `FontAtlas::load` 的职责过宽：FreeType 初始化、face 打开、2048×2048 图集分配、字形栅格化、metrics 计算、ASCII 预加载全在一个函数里；失败路径只在局部返回，重复调用 `load` 会覆盖 `library`/`face` 指针，存在资源泄漏风险。
- 图集固定 2048×2048，`addGlyph` 只返回“图集已满”，没有扩容/分页/多图集策略。对于多字号 + 非 ASCII 文本，这是功能边界，不只是实现细节。
- `TextRenderer` 同时做布局（`buildTextVertices`）、顶点生成、GPU 上传（`upload`）和绘制（`draw`）。建议拆成纯 CPU 的 `TextLayout` / `TextMeshBuilder`，`TextRenderer` 只负责 GPU 资源和 `draw`。
- `initialize` 参数过多且以 `bool + std::string& error` 返回；与核心 `Expected` 风格不一致。辅助库可以有自己的错误风格，但应统一并写入文档。

**`ActionMap`**

- 同时承担绑定注册表、动作状态求值和 `Window` 适配。`state(name, window)` 让绑定表依赖具体窗口快照，不利于测试和手柄扩展。建议引入 `InputSnapshot`（键、鼠标、手柄），`ActionEvaluator` 只读快照。
- `addAction` 返回 `Action&`，后续 `actions_.push_back` 会使引用/指针失效；同时允许外部直接改 `bindings` 绕过校验。建议返回稳定 ID，或把 `Action` 设为只读视图。
- 导出类把 `std::vector<Action>` 放在头文件，ABI 不稳定；如果这是有意的头文件内联库，应在文档中说明，不要与 pimpl 类混用同一套 ABI 预期。

**`Scene`**

- 作为 ECS 门面是合理的，但 `updateWorldTransforms` 的 `resolve` 递归没有显式环检测；`setParent` 也不阻止自环/父链成环。当前用状态表避免无限递归，但结果可能是错误的世界变换而不是报错。
- `extractRenderItems` 追加到 `out` 而不清空，契约未说明；调用方容易重复累积。建议明确“append”语义或提供 `clear` 选项。
- 头文件缺少 `<limits>`（使用了 `std::numeric_limits`），并包含未使用的 `<unordered_map>` / `<utility>`；属于 P2 头文件卫生。

**`World` / `Terrain`**

- `HeightField` 的数据与采样保持内聚，合理。
- `Terrain.h` 同时承载高度场、地形分块、立方球方向/纹理坐标、chunk、整球、patch mesh。建议按能力拆头，保留一个 `Terrain.h` 聚合头以兼容调用方。
- `SphereHeightFunction` 使用 `std::function`，每个顶点调用一次；对于大网格有虚调用/间接调用开销。若性能敏感，可用模板参数或 `function_ref`；这属于接口设计选择，应在文档中说明。
- `World` 组合 `HeightField` + `Scene`，并转发提取，作为领域聚合可以接受；但它不是“单一职责”的服务类，后续不要继续把 LOD/分页/碰撞塞进去。

**`Manipulator`**

- `hitTest` 是纯几何查询，`begin/update/end` 是拖拽状态机，`update` 又包含变换增量计算。首个切片可以接受；若继续扩展旋转/缩放/多手柄，建议拆 `HitTester` 与 `DragController`。
- `begin` 返回 `bool` 但没有错误原因；`update` 在未开始拖拽时的行为应在契约中写明。

------

## 5. 函数级职责评审

以下函数不是“行数超标”这么简单，而是把多个抽象层次混在一个函数里。行数为工作区近似值，用于判断复杂度。

| 函数 | 近似规模 | 混合的职责 | 建议 |
| --- | --- | --- | --- |
| `Renderer::create` | 约 110 行 | 设备、时间戳、allocator、sync、command pool、backend、GPU-driven、默认相机、默认 pass | 提取 `initializeContext`、`initializePolicies`、`initializeDefaultGraph` |
| `Renderer::createHeadless` | 约 100 行 | 与 `create` 基本重复 | 与 `create` 共用 `initializeCommon` |
| `Renderer::beginFrame` | 约 150 行 | swapchain、slot、命令池、图像采集、计时回读、同步、相机、命令缓冲、帧状态 | 拆 `acquireFrame`、`prepareCommandBuffer`、`buildFrameParams`、`publishFrameState` |
| `Renderer::endFrame` | 约 210 行 | 剔除、间接状态、transform 缓冲、原生屏障、计时、图编译/执行、present、提交、恢复、GC | 拆 `prepareDrawState`、`recordGraph`、`submitFrame`、`finalizeFrame` |
| `Renderer::createTexture` | 约 80 行 | 校验、image、上传、view、wrapper、destroy lambda | 与 `copyTexture` 共用 `makeTextureResource` |
| `Renderer::copyTexture` | 约 55 行 | 创建 image/view/wrapper + 再调用 blit | 同上；blit 独立 |
| `Renderer::saveTexture` | 约 40 行 | 回读 + PPM 文件格式写出 | 移到调试/导出工具 |
| `Renderer::set*Policy` | 8 个方法 | 空检查、mid-frame 检查、交换、校验、回滚、具体后端初始化 | 提取通用替换流程 + 策略生命周期 |
| `RenderGraph::compile` | 约 120 行 | 校验、依赖边、拓扑排序、屏障规划、backend 资源创建 | 已部分拆分；继续提取 `GraphValidator` / `DependencyGraph` |
| `RenderGraph::execute` | 约 165 行 | 屏障、附件解析、subpass、计时、submit policy、pass callback、结束 | 提取 `PassExecutor` |
| `RenderGraph::exportDot` / `exportJson` | 约 60 / 200 行 | 诊断序列化 | 移到 `RenderGraphDiagnostics` |
| `FontAtlas::load` | 约 75 行 | FreeType 初始化、字体打开、图集分配、metrics、字形预加载 | 拆 `FontFile` / `GlyphAtlasBuilder` |
| `TextRenderer::update` / `updateBlocks` | 约 20 / 25 行 | 布局 + 顶点生成 + GPU 上传 | 布局与上传分离 |
| `buildTextVertices` | 约 135 行 | 布局、对齐、字形排版、粗体/斜体/下划线/删除线、NDC 变换 | 拆 `TextLayout` + `TextGeometry` |
| `ActionMap::state` | 约 40 行 | 遍历绑定、读取窗口状态、合并 pressed/held/released | 拆 `ActionEvaluator` + `InputSnapshot` |

判断标准建议：一个函数只做“同一抽象层”的事；如果函数内部出现“校验 → 分配 → 上传 → 记录状态 → 写文件”这类跨层序列，就应拆分。不要把行数当作唯一指标，但超过约 80 行且包含多个分支层次时，应优先考虑拆分。

------

## 6. 原则逐项结论

### 6.1 单一职责（SRP）

**结论：模块边界基本正确，类/函数层面存在明显超载。**

- 合格：`MeshData`、`RenderItem`、`BoundingBox`、`Camera`、`DeletionQueue`、`EscapeHatch`、`anim` 的采样函数、`effex` 的小工具。
- 需要拆分：`Renderer`、`RenderGraph`、`PassBuilder`、`CommandBuffer`、`TextRenderer`、`FontAtlas`、`ActionMap`、`Scene` 的部分系统、`Terrain` 的多组构建函数。
- 不建议过度拆分：`Material` 的“声明 + 绑定值 + pipeline 句柄”是 ADR-017 的刻意取舍；保留门面，但把 pipeline 实现细节继续压在 backend。

### 6.2 开闭原则（OCP）

**结论：策略扩展点存在，但新增策略仍可能需要改 `Renderer`。**

具体证据：

- `validateProfile` 用 `strcmp(profile.lifetime->name(), "AutoLifetimePolicy")`、`"GpuDrivenSubmitPolicy"`、`"GpuCullPolicy"` 判断组合合法性；
- `Renderer::create` / `setSyncPolicy` / `setAllocatorPolicy` / `setCullPolicy` / `setCommandPoolPolicy` 通过 `asVulkanSyncPolicy`、`asVulkanAllocatorBinding`、`asGpuCullBackendBinding`、`asVulkanCommandPoolPolicy` 下探具体实现；
- `BackendPolicy` 并未决定实际 backend，`VulkanGraphBackend` 仍按设备能力选择路径。

建议：

1. 把“组合约束”提升为策略接口能力：例如 `requiresCompute()`、`requiresTimeline()`、`supportsExternalInjection()`、`requiresManualLifetime()`，由 `validateProfile` 读取能力而不是名称。
2. 把“需要设备初始化”的策略提升为显式生命周期接口：`initialize(DeviceServices&)` / `shutdown()`，由 `Renderer` 统一调用，避免具体类型下探；Vulkan 专用适配放在 `src/policy` 内部。
3. 若必须保留 `dynamic_cast`，把它限制在一个 `PolicyBackendAdapter` 中，并保证新增策略只需改适配层，不改 `Renderer` 主流程。
4. `BackendPolicy` 要么参与 backend 选择，要么删除；不要让一个“策略”只提供未被使用的 capability。

### 6.3 里氏替换（LSP）

**结论：多数策略实现可替换，但部分接口默认行为削弱了契约。**

- `CommandBuffer` 的默认空实现让“实现接口”不等于“支持能力”；调用方无法依赖接口承诺。
- `LifetimePolicy::retain` 默认返回 `NotImplemented`，`release` 默认转发 `retire`；接口同时描述“可选引用计数”和“必须的 retire”，调用方无法统一使用。建议拆 `LifetimePolicy` 与 `RefCountLifetimePolicy`，或把引用计数能力做成 `optional` 接口。
- `CullPolicy::gpuResult` 默认 `false` 是合理的可选能力，因为注释明确“CPU 策略保持默认 false”；这属于可接受的默认。
- `AllocatorPolicy::supportsGpuAllocation` 默认 `false` 同样合理，但应确保所有调用方都检查它。
- `Expected` 在错误访问时 `assert`，发布构建下可能未定义行为；这不是 LSP 问题，但属于接口契约需要明确的边界。

### 6.4 接口隔离（ISP）

**结论：策略接口拆分较好；核心录制接口和描述结构偏胖。**

- 需要拆分：`CommandBuffer`（至少按 compute/query/indirect/debug 分组）、`RenderGraphBackend`（创建/过渡/渲染 pass/present 分组）、`MaterialDesc`（按 shader/descriptor/pipeline/instance 分组）、`Material::Binding`（按绑定类型变体化）。
- 头文件级别：`Material.h` 不应为了 `TextureFormat` 包含 `PassBuilder.h`；`loom_ext/*` 不应为了少数类型包含 `Loom.h`。
- 不要为了 ISP 把每个方法都拆成独立接口；按“客户端使用场景”拆，而不是按单个函数拆。

### 6.5 依赖倒置（DIP）

**结论：公开层依赖抽象的方向正确；实现层和错误域存在反向依赖。**

- 正确：`Renderer` 公开 API 只接收 `Profile` 中的策略接口、`FrameContext`、`SubmitContext`；`RenderGraph` 不持有 `Renderer`。
- 不足：`Renderer.cpp` 依赖 `SyncPoliciesInternal.h`、`CommandPoolPoliciesInternal.h`、`GpuDrivenPoliciesInternal.h`、`AllocatorPoliciesInternal.h`，并通过名称/下转型识别具体策略；这是实现层的高层模块依赖低层细节。
- 边界：核心 `Error` 依赖导入域错误码，属于核心反向感知辅助库语义。
- 封装：`include/loom/internal/*` 让客户端可以依赖实现细节，削弱了 DIP。

### 6.6 封装、RAII、组合

- **封装**：pimpl 类做得好；但公开资源类的 `setNativeHandle` / `setDestroy`、`ActionMap::addAction` 返回可变引用、`Material::bindings()` 返回内部 span，都是不变量泄漏点。
- **RAII**：所有权包装是亮点；但 `ResourceManager` 失效后的删除器、`waitIdle` 在资源析构中的同步阻塞、两套生命周期机制需要收敛。
- **组合**：策略组合、`Renderer` 内部服务组合、`World` 组合 `Scene` + `HeightField` 都是正确方向；不建议引入 `IRenderer` 之类的虚门面来“面向对象化”，ADR-019 的 pimpl 门面更合适。

------

## 7. 建议重构顺序

### 7.1 第一阶段：低风险接口卫生（P2/P1）

1. 新增 `ResourceDesc.h`，迁移 `TextureFormat` / `TextureDesc` / `DepthFormat` / `DepthDesc` / `BufferDesc`；`PassBuilder.h`、`Material.h`、`BufferView.h`、`import/Image.h` 改为包含新头。
2. 把 `include/loom/internal/*` 移到 `src/internal/` 或 `src/device/`；公开头只保留必要前向声明。测试通过内部 include 目录访问。
3. 删除或补全空的 `Pipeline`；删除未使用的 `PipelineOwner` / `PipelineHandle`，或在契约中定义最小 opaque 接口。
4. 移除未使用/未集成的策略方法，或补上调用点：`BackendPolicy` 的 backend 选择、`PresentPolicy::resolveMode` / `frameRateLimit`、`LifetimePolicy` 的 `acquire` / `retire`。
5. 补 `<limits>`、`<cstddef>` 等缺失头，删除未使用 include。
6. 禁止 `ResourceView` 绑定右值所有者；为 `bindings()` / `bindingSnapshot()` 写明生命周期与线程约束。

### 7.2 第二阶段：拆分 `Renderer` 的资源与 IO（P0/P1）

1. 提取 `ResourceService`：Mesh/Material/Texture/Buffer/BufferView/QueryPool/RecordedCommands 的创建逻辑，`Renderer` 方法只转发。
2. 提取 `TextureTransferService`：copy/blit/clear/read；`saveTexture` 移到调试/导出工具。
3. 提取 `createTexture` / `copyTexture` 共用的 image + view + destroy 包装。
4. 提取 `initializeCommon`，消除 `create` / `createHeadless` 重复。
5. `Renderer.h` 的测试 friend 钩子移到内部测试支持头，或提供只读 `diagnostics()`。

### 7.3 第三阶段：帧循环与策略生命周期（P0）

1. 拆分 `beginFrame` / `endFrame` 为准备、录制、提交、收尾四个阶段。
2. 引入 `PolicyManager` 或 `replacePolicy` 辅助，消除 8 个 `set*Policy` 的重复流程。
3. 用能力查询替代 `name()` 字符串判定；把 Vulkan 专用初始化收进策略生命周期/适配层。
4. 让 `LifetimePolicy` 真正参与资源退休，或删除未使用部分，只保留 `DeletionQueue` 一条路径。
5. 明确“资源所有者必须先于 `Renderer` 销毁”的契约，并在 `ResourceManager` 失效时避免 `delete` 丢失。

### 7.4 第四阶段：`CommandBuffer` 与 `RenderGraph`（P0/P1）

1. 拆分 `CommandBuffer` 能力；删除静默空实现，或改为 `Expected` / `capabilities()` 显式失败。
2. 把 `RenderGraph` 的间接绘制、item transform、提交能力从图状态移到 `SubmitContext` / 帧提交状态。
3. 提取 `PassExecutor`、`GraphValidator`、`RenderGraphDiagnostics`。
4. 明确 `RenderGraph::compile` 的错误契约；如果保留 `bool`，增加可查询错误信息。

### 7.5 第五阶段：辅助库（P1/P2）

1. `text`：已完成公开头收敛、`TextLayout` / `TextMeshBuilder` / `TextRenderer` 拆分、`Expected` 错误契约与换行/测量；后续可拆 `FontAtlas` 内部 glyph cache 与 packer。
2. `input`：已完成 `ActionMap` / `ActionEvaluator` 拆分与 `InputSnapshot` 解耦；后续返回稳定 ID、考虑 pimpl。
3. `scene`：已完成环检测、脏变换增量更新与 effective visibility 缓存；后续明确 `extractRenderItems` 的 append 语义，并做并行变换/bounds culling。
4. `world`：按能力拆 `Terrain.h`；`World` 保持组合门面，不继续加职责。
5. `manipulator`：已完成 OSG 风格 `MotionCommand`/`Constraint`/`Dragger`/camera manipulator/`GizmoRenderer`；后续补约束注册表与更多 gizmo 样式。
6. `import`：已增加格式检测与统一 mesh/texture 分发；后续按需拆 `Gltf.h`，保持核心错误码与导入错误域分离。
7. `anim`：已完成类接口、`validate` / `Expected`、importer adapter 与 sample 复用；后续状态机/混合树。

### 7.6 验收建议

- 每个阶段只改一个关注点；公开头文件变更按 `09-LOOM-CODING-STYLE.md` 与 `07-LOOM-DATA-CONTRACTS.md` 同步。
- 第一阶段用 `python tools/doc_check/doc_check.py` 和相关头文件编译检查；第二阶段后运行 `renderer_contract` 及相关 sample；第三阶段后运行同步/生命周期/命令池相关 contract；第四阶段后运行 render graph 与 GPU-driven contract；第五阶段按模块运行各自测试。
- 拆分服务时优先使用**组合与委托**，不要把所有门面改成纯虚接口；ADR-019 的 pimpl 方向应保持。
- 每引入一个新服务，先定义它的单一职责和不变量；不要出现“`ResourceService` 顺便管理帧同步”这类新的 God object。

------

## 8. 接口审查清单

后续新增或修改公开接口时，建议逐项自检：

1. 这个类型/函数能否用一句话说明职责？如果不能，是否应该拆分？
2. 新增一个策略、格式或后端，是否需要修改 `Renderer` / `RenderGraph` 的 `if` 或 `dynamic_cast`？
3. 接口中的每个方法是否都有真实调用方？没有调用的承诺是否应删除？
4. 可选能力是否用 `default` 空实现伪装成“已支持”？失败是否可见？
5. 公开头文件是否暴露了 `void*`、GPU 快照、销毁回调、内部容器？能否移到 `src/`？
6. 描述结构是否允许非法组合？能否用嵌套结构、`variant` 或校验函数让非法状态不可表示？
7. 资源所有者与 `Renderer` 的销毁顺序是否有明确契约？删除器在 manager 失效时会怎样？
8. 返回值是只用对了 `Expected`，还是混用 `bool + string&`、空对象、`assert`？同一层是否一致？
9. 是否为了“面向对象”引入了不必要的继承/虚接口？能否用组合、值类型、回调替代？
10. 这个类/函数是否有超过一个“变化原因”？如果需求变化时总是同时改它，说明职责需要重新划分。

------

## 9. 与其他文档的关系

| 文档 | 关系 |
| --- | --- |
| `07-LOOM-DATA-CONTRACTS.md` | 公开 API 的唯一契约；本文只评审，不定义新契约 |
| `09-LOOM-CODING-STYLE.md` | 命名、pimpl、接口约束；本文的重构建议必须按它落地 |
| `10-LOOM-LIBRARY-STRUCTURE.md` | 核心/辅助库边界；本文的模块拆分建议服从其依赖矩阵 |
| `adr/` | 改变公开 API 或架构边界时仍需新增/更新 ADR；本文不替代 ADR |
| `05-LOOM-ARCHITECTURE.md` | 核心内部分层；本文的 `Renderer` / `RenderGraph` 拆分建议应与它保持一致 |

**一句话总结：Loom 的模块边界和所有权模型方向正确，主要问题集中在 `Renderer` 门面过载、策略抽象未完全倒置、`CommandBuffer` 胖接口与静默默认实现、以及内部实现头文件泄漏。按“先头文件卫生、再资源/帧循环拆分、再策略生命周期、最后录制与图执行”的顺序推进，可以在不破坏现有契约的前提下逐步降低每个模块的变化原因。**

------

## 10. 执行记录（2026-11-17）

| 切片 | 状态 | 内容 |
| --- | --- | --- |
| 1A 资源描述头拆分 | 已完成 | 新增 `include/loom/ResourceDesc.h`；`PassBuilder.h`、`Material.h`、`BufferView.h`、`import/Image.h`、`internal/Texture.h`、`VulkanConversions.h` 解除对 `PassBuilder.h` 的依赖 |
| 1B include 卫生 | 已完成 | `Scene.h` 补 `<limits>` 并移除未使用 include；`Input.h` / `Terrain.h` / `Renderer.h` 补标准头；`Input::actionCount` 使用 `std::size_t` |
| 1C internal 头可见性 | 已完成 | `ExternalSemaphore.h` 移至 `include/loom/ExternalSemaphore.h`；其余 internal 头移至 `src/private/loom/internal/`；`loom`、tests、`secondary_commands` 使用私有 include 路径 |
| 7.2 Renderer 资源/纹理服务 | 已完成 | 新增 `src/device/RendererResourceService` 与 `src/device/TextureService`；`Renderer` 公开方法保持签名并委托；`GpuResourceLifetime` 抽到共享内部头 |
| 7.3 策略能力查询与生命周期 | 已完成 | `LifetimePolicy::isAutomatic()`、`SubmitPolicy::requiresGpuDriven()`、`CullPolicy::requiresGpuBackend()` 替代 `validateProfile` 中的 `name()` 字符串判定；`ResourceManager` 退休资源时通过 `LifetimePolicy::acquire` / `retire` 路由；`beginFrame` / `endFrame` 拆分为准备、录制、提交、收尾阶段；8 个 `set*Policy` 走统一 `replacePolicy` 流程 |
| 7.4 CommandBuffer 能力接口 | 已完成 | 核心 `CommandBuffer` 保持纯虚；compute / indirect / query / secondary 拆为可选能力接口；删除静默空实现与默认 stride；`bindInstanceBuffer` 显式 binding；见 ADR-025 |

验证结果：Release 全量构建通过；非显示契约 210/210 通过；`Renderer` 的 compute / query / secondary / texture / material 重点契约 9/9 通过；`doc_check` 0 error / 0 warning。`Renderer` 的 `SimpleProfileRunsFrames` / `FenceArrayProfileRunsFrames` / `SwitchSyncPolicyTimelineToFenceArray` 通过。

后续进入 §7.5：按 `text` / `input` / `scene` / `world` / `manipulator` / `import` 的顺序处理辅助库的职责拆分。
