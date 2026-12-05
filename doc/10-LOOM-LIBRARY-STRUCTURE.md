# 10. Loom 分库原则与辅助库边界

> 本文档定义 `loom` 核心库与辅助库的职责边界、依赖方向、构建规则与验收门槛。它回答“什么必须留在核心渲染库、什么应该放进辅助库、辅助库之间如何依赖”，不定义新的公开类型或渲染 API。
>
> 与 `01-LOOM-PHILOSOPHY.md` 和 `02-LOOM-NON-GOALS.md` 冲突时以这两份文档为准；公开 API 以 `07-LOOM-DATA-CONTRACTS.md` 为准；分层与依赖规则以 `05-LOOM-ARCHITECTURE.md` 为准。本文档只补充“库的拆分”这一层。

------

## 1. 目标与范围

分库的目标不是“把代码拆小”，而是：

1. **让核心库只承担渲染机制**：设备、交换链、渲染图、资源、管线、同步、生命周期、提交、查询、可调试性。
2. **让领域能力可以独立演进**：几何处理、场数据、大尺度世界、场景管理、文本、输入、动画各自成库，不污染核心。
3. **让依赖单向、可检查**：辅助库依赖核心，核心不依赖辅助库；辅助库之间不形成环。
4. **让可选能力真正可选**：不构建 `loom-geometry` 或 `loom-world` 时，核心仍然完整可用。
5. **让测试边界清晰**：核心契约测试不依赖辅助库；辅助库有自己的契约与集成测试。

本文档**不**定义具体 API、不承诺所有规划库都会实现。新增库或改变边界时，按 §13 的流程更新本文档；涉及公开 API 时另走 ADR。

------

## 2. 术语

| 术语 | 含义 |
| --- | --- |
| **核心库** | `loom`。只提供渲染机制与场景无关的数据契约。 |
| **渲染扩展** | 依赖核心、但只提供可选渲染能力（文本、阴影、天空、体积、PBR 等）的库。 |
| **领域辅助库** | 把某一领域数据转换为核心可消费的渲染数据（几何、场数据、大尺度世界、场景/ECS）的库。 |
| **应用层** | 使用核心与辅助库的最终程序，包括游戏逻辑、编辑器、业务流程。 |
| **外部库** | 第三方或项目外能力，例如物理、音频、脚本、网络、几何内核、场求解器。 |

本文档中的“辅助库”泛指渲染扩展与领域辅助库，不包含外部库。

------

## 3. 分层模型

依赖方向只能向下：

```text
应用层 / 游戏逻辑 / 几何业务流程 / 场数据业务流程
        │
        ├── loom-geometry loom-field(设计稿) loom-world
        │        │               │               │
        │        └──────┬────────┴──────┬────────┘
        │               │               │
        ├──────── loom-scene ───────────┤
        │               │               │
        ├── loom-text / loom-ui / loom-input / loom-animation
        │               │               │
        ├──────── loom-effex（可选渲染扩展）
        │               │               │
        ├──────── loom-importer（资产导入）
        │               │               │
        └────────────── loom（核心）─────┘
                        │
                 Vulkan / VMA / GLFW / glm
```

辅助库可以依赖核心和“更底层”的辅助库；核心不得反向依赖任何辅助库。允许的依赖以 §7 的矩阵为准，不以目录位置猜测。

------

## 4. 分库原则

### R1：核心只做渲染机制，不做领域语义

`loom` 只回答“怎么画”：设备、交换链、渲染图、资源、管线、屏障、提交、呈现、查询、调试标记。

核心**不得**出现：

- 场景 / 实体 / 节点 / 动画器 / 控件等应用层概念；
- 地形 / 瓦片 / 椭球 / 坐标参考系等领域概念；
- 边界表示 / 面 / 边 / 场 / 探针等领域概念；
- 具体文件格式解析（OBJ / glTF / STEP / VTK / KTX 等）。

判断规则：如果某个类型离开某个应用领域就没有意义，它不属于核心。

### R2：依赖只能从辅助库指向核心

`loom` 的源码、公开头文件和 CMake 目标不得 include、link 或前向声明任何辅助库类型。辅助库可以依赖核心，核心不能依赖辅助库。

违反示例：

- `include/loom/Renderer.h` 前向声明 `loom::scene::Node`；
- `loom` 的 CMake 链接 `loom-scene`；
- 核心测试为了构造数据而 include `loom/import/Import.h`。

### R3：辅助库之间不得形成环

辅助库之间只允许“高层依赖低层”：

- `loom-ui` → `loom-text`；
- `loom-world` → `loom-scene`；
- `loom-geometry` → `loom-importer` / `loom-text`；
- `loom-field` → `loom-effex` / `loom-text`。

禁止：

- `loom-text` 反向依赖 `loom-ui`；
- `loom-scene` 反向依赖 `loom-world` 或 `loom-geometry`；
- `loom-effex` 依赖任何领域辅助库。

出现双向需求时，把共享能力下沉到更低层，或通过核心公开接口/回调解耦，不允许互相 link。

### R4：场景是数据，核心只消费扁平 `RenderItem`

场景图、ECS、装配树、分页调度、LOD 选择都属于辅助库。辅助库负责把场景转换为 `RenderItem` 列表和资源句柄，核心只按扁平列表执行。

核心不得：

- 遍历场景层级；
- 理解父子变换；
- 理解 LOD 或分页状态；
- 依赖某个场景库的节点类型。

这条原则是 `01-LOOM-PHILOSOPHY.md` “场景是数据，渲染是工作图”在库边界上的直接体现。

### R5：双精度世界坐标在辅助库，核心使用 RTC 相对坐标

大尺度地形、大型工程装配和大型仿真模型需要双精度世界坐标；核心渲染管线保持 float。

边界规定：

- 辅助库保存 `double` 世界位置、变换、包围盒和相机位置；
- 每帧由辅助库选择渲染原点（相机位置或相机附近的网格点）；
- 核心接收**相对渲染原点**的 float 变换和包围盒；
- 核心通过 `RenderOrigin` / `FrameParams` 一类的最小机制接收原点，具体 API 由契约与 ADR 决定；
- 核心不全面引入 `dmat4` / `dvec3` 作为公开渲染类型。

这样既保留 float 渲染性能，又不在核心扩散双精度类型。没有 RTC 的核心能力，辅助库无法独立解决大尺度世界和超大装配的抖动问题，因此 RTC 属于核心机制。

### R6：GPU 资源归核心，CPU 场景与调度归辅助库

- 核心拥有 `Mesh` / `Texture` / `Buffer` / `Material` / `Pipeline` / `DeletionQueue` / 帧同步对象；
- 辅助库拥有 CPU 场景数据、双精度变换、分页队列、资产缓存、线程池、LOD 选择结果；
- 辅助库通过核心公开接口创建/更新/销毁 GPU 资源，不直接持有核心内部实现；
- 辅助库不得把 CPU 场景对象的所有权语义塞进核心资源类型。

`OwnedResource` / `ResourceView` / `BorrowedResource` / `SharedResource` 仍是核心资源层的唯一所有权模型。

### R7：资产导入是辅助库

文件格式解析、解码、转换、缓存策略不属于核心。现有 `loom-importer` 是第一个辅助库先例；后续几何、场数据、世界资产导入继续独立成库。

核心只提供：

- `MeshData` / `TextureDesc` / `BufferDesc` 等渲染输入契约；
- 上传与资源创建接口；
- 错误类型与 `Expected`。

核心不解析：

- OBJ / glTF / FBX / STEP / JT / IFC；
- VTK / CGNS / Exodus / HDF5；
- KTX / DDS / PNG / JPEG 的具体容器；
- 任何网络协议或瓦片格式。

### R8：文本、UI、输入、动画、游戏逻辑都在辅助库

- 文本与 billboard：`loom-text`；
- UI 布局与控件：`loom-ui`；
- 键盘/鼠标/手柄与动作映射：`loom-input`；
- 动画运行时、状态机、混合：`loom-animation`；
- 游戏逻辑、物理、音频、网络、脚本：应用层或外部库。

核心可以保留最小窗口/交换链适配，因为 `Renderer` 需要 surface；但核心不承担游戏输入语义、UI 框架或动画系统。

### R9：可选渲染能力放渲染扩展

PBR/IBL、阴影、天空/大气、体积渲染、后期效果等可以放在 `loom-effex` 或独立扩展库。

核心只提供它们需要的机制：

- 渲染图与多 pass；
- 纹理/3D 纹理/cubemap；
- MSAA / MRT / load-store；
- 裁剪平面；
- 描述符与管线状态；
- compute 与查询。

具体材质、shader、pass 组合、资产约定放扩展库，避免核心重新长出“内置材质库”。

### R10：公开头文件与命名空间必须有边界

- 所有库位于仓库根目录 `loom/` 下：核心为 `loom/loom/`，辅助库为 `loom/loom-<module>/`，其下固定为 `include/` 与 `src/`；
- 核心公开头文件：`loom/loom/include/loom/` 顶层与核心子目录；
- 辅助库公开头文件：`loom/loom-<module>/include/loom_ext/<module>/`；`loom-importer` 只公开 `loom/loom-importer/include/loom/import/Import.h`，其余实现头位于 `src/import/`；
- 每个库的 include 搜索根是 `loom/loom-<module>/include`，源码中的 `<loom/...>` 与 `<loom_ext/...>` 路径保持不变；
- 辅助库命名空间使用 `loom::<module>`，例如 `loom::scene`、`loom::world`、`loom::geometry`、`loom::field`、`loom::text`；
- `Loom.h` 只聚合核心公开头，不聚合任何辅助库；
- 核心头文件不得 include 辅助库头文件；
- 辅助库头文件可以 include 核心头文件。

CMake 目标命名使用 `loom-<module>`（连字符），别名使用 `loom::<module>`。例如：

```text
loom
loom-importer
loom-effex
loom-text
loom-ui
loom-input
loom-animation
loom-scene
loom-world
loom-geometry
loom-field
```

### R11：构建与链接必须可检查

- 核心只链接第三方依赖、Vulkan/VMA、GLFW、glm 与平台库；
- 辅助库链接核心，以及 §7 允许的更低层辅助库；
- 不允许循环链接；
- 辅助库必须是可选的：不构建某个辅助库时，核心和其余库仍能构建；
- 每个辅助库有自己的 `LOOM_BUILD_<MODULE>` 选项（或等价的 CMake 开关）；
- 安装/导出时，核心与辅助库使用独立 target，避免“装一个几何库却带出整个世界库”。
- 已提供 `LoomTargets` / `LoomConfig.cmake` 安装导出；`tools/install_check/run_install_check.py` 会安装到临时前缀并构建最小外部 consumer，验证只依赖公开头与导出 target。

### R12：测试边界跟随库边界

- 核心契约测试只依赖核心；
- 辅助库测试可以依赖核心与自己的下层辅助库；
- 核心测试不得为了构造场景而链接 `loom-importer` / `loom-scene`；`loom-geometry` 仅允许测试图元生成与 Renderer 集成测试临时使用。
- 辅助库必须具备至少一个“从领域数据到 `RenderItem` / 核心资源”的集成测试；
- `doc_check`、层依赖检查、目标依赖检查纳入 CI。

### R13：能力上收必须证明，不能“顺手放核心”

某个能力从辅助库上收到核心，必须同时满足：

1. 至少两个独立辅助库需要它；
2. 无法通过核心现有公开接口优雅实现；
3. 上收后仍符合“核心只做渲染机制”；
4. 走 ADR，并更新 `07-LOOM-DATA-CONTRACTS.md` 与本文档。

反之，如果核心开始出现领域语义，应按 R14 下放到辅助库。

### R14：领域语义下沉，核心保持可解释

当核心出现以下信号时，应把能力下沉：

- 类型名包含领域词（地形、装配、场、瓦片、边界表示）；
- 需要理解文件格式或业务状态；
- 只有某一个应用场景使用；
- 让核心的构建依赖增加了一个非渲染库。

下沉后，核心只保留它需要的机制（例如 3D 纹理、动态网格、异步上传），领域逻辑回到辅助库。

------

## 5. 核心库的职责清单

### 5.1 必须留在核心

| 能力 | 原因 |
| --- | --- |
| Vulkan 设备、实例、交换链、呈现 | 渲染器基础 |
| `Renderer` / `RenderGraph` / `PassBuilder` | 渲染调度与资源生命周期 |
| `Mesh` / `Texture` / `Buffer` / `Material` / `Pipeline` | GPU 资源抽象 |
| 描述符、管线状态、push constant | 绘制机制 |
| 同步、时间线、删除队列、生命周期策略 | 正确性基础 |
| 分配器、命令池、呈现策略 | 渲染后端机制 |
| 剔除机制与逐视图剔除上下文 | 多 pass/多视图正确性 |
| RTC / 渲染原点 | 大坐标渲染机制 |
| 动态网格更新、异步上传、transfer queue | 地形/场数据/大资产的基础机制 |
| 2D / 2D array / 3D / cubemap 纹理 | 渲染资源类型 |
| MSAA / MRT / load-store / 资源别名 | 渲染图与附件机制 |
| 裁剪平面、stencil、depth bias、depth compare | 渲染状态机制 |
| ID buffer / 查询 / 回读基础 | 拾取与诊断机制 |
| `EscapeHatch` | 唯一原生逃生舱 |
| 最小窗口/交换链适配 | `Renderer` 需要 surface；输入语义不在此列 |

### 5.2 不应留在核心

| 能力 | 应放位置 |
| --- | --- |
| 场景图 / ECS / 装配树 | `loom-scene` 或应用层 |
| LOD 选择 / 分页调度 / 瓦片缓存 | `loom-scene` / `loom-world` |
| 大尺度地形、立方球、碰撞 | `loom-world` |
| 边界表示导入/三角化、选择、测量、标注 | `loom-geometry` |
| 场数据读取、映射、等值面、体积、色标 | `loom-field` |
| OBJ / glTF / KTX / 图片导入 | `loom-importer` |
| 文本 / billboard / 字体图集 | `loom-text` |
| UI 控件 / 布局 / 图表 | `loom-ui` |
| 键盘/鼠标/手柄动作映射 | `loom-input` |
| 动画运行时 / 状态机 / 混合 | `loom-animation` |
| PBR / IBL / 阴影 / 天空 / 大气 / 体积 | `loom-effex` 或独立扩展 |
| 物理 / 音频 / 网络 / 脚本 / 编辑器 | 应用层或外部库 |
| GIS / CRS / 影像 / 高程图层 / 瓦片网络 | 当前非目标；未来单独领域库 |

------

## 6. 辅助库目录

> 下表是目标边界，不代表所有库都已实现。新增库时，目标名、职责、依赖列必须同时补入本表与 §7。
>
> 状态说明：**已存在** = 已有实现；**规划** = 进入开发计划；**设计稿（暂不开发）** = 只保留边界、职责与依赖设计，当前不实现、不生成 target、不排期。

| 库 / 目标 | 状态 | 职责 | 允许依赖 |
| --- | --- | --- | --- |
| `loom` | 已存在 | 核心渲染机制 | 第三方 / Vulkan / VMA / GLFW / glm |
| `loom-importer` | 已存在 | OBJ / glTF / 图片 / KTX1 导入 | `loom` |
| `loom-effex` | 已实现（粒子/后处理分层） | 全屏后处理、`FullscreenEffect`、CPU/GPU 粒子、3D emitter/affector、billboard/soft particle；PBR/阴影/大气在核心或后续效果层扩展 | `loom` |
| `loom-text` | 已实现（FreeType/SDF） | FreeType/SDF 文本、字形图集、布局/换行、`TextPainter`/`TextDraw`；billboard 后续扩展 | `loom`（FreeType 为第三方） |
| `loom-ui` | 已存在（首个切片） | widget 树、布局、样式、UIManager；绘制后端与控件见 `11-LOOM-UI.md` | `loom`（`loom-text` 在文本控件阶段接入） |
| `loom-input` | 已实现（快照/求值分离） | `InputSnapshot` + `ActionMap`/`ActionEvaluator`、键鼠动作映射；手柄、稳定 Action ID 后续扩展 | `loom`（最小窗口层） |
| `loom-animation` | 已实现（类接口 + adapter） | `AnimationSampler`/`Pose`/`Clip`/`Player`、`Expected` 错误契约、importer adapter；状态机/混合树后续 | `loom` |
| `loom-scene` | 已实现（层级/可见性/脏变换） | 基于 EnTT 的 ECS 实体/组件、`Parent` 层级、双精度变换、可见性继承、脏变换增量更新、`RenderItem` 提取；LOD/分页后续扩展 | `loom`（EnTT 为第三方） |
| `loom-world` | 已存在（首个切片） | double 高度场、双线性采样/法线、分块网格与 scene 包装；LOD/分页/碰撞/cube-sphere 后续扩展 | `loom`、`loom-scene`、可选 `loom-effex` / `loom-text` |
| `loom-manipulator` | 已实现（OSG 风格可扩展） | `MotionCommand`/`Constraint`/`Dragger` 对象 gizmo、内置轴/平面/环/缩放 dragger、`DofMask`、`Orbit/Fly/FirstPersonCameraManipulator`、`GizmoGeometry`/`GizmoRenderer` | `loom`、`loom-input`、`loom-scene` |
| `loom-geometry` | 已实现（图元生成子集） | 基础图元生成：triangle / quad / plane / cube / circle / ellipse / sphere / cylinder / cone / torus；导入、拓扑、选择、测量、标注等待扩展 | `loom`、`loom-importer`（未来）、`loom-text`（未来）、`loom-ui`（未来） |
| `loom-field` | 设计稿（暂不开发） | 场数据读取、映射、色标、等值面、体积、流线、时间步 | `loom`、`loom-importer`、`loom-effex`、`loom-text`、`loom-ui` |
| `loom-prototype-shaders` | 已实现（便利层，实验性，不发布） | 预设 SPIR-V 着色器（纯色/纹理/简单 PBR/全屏三角形）、`PrototypePipelineBuilder`、`PrototypeScene::loadFromFile` 一站式导入、`PrototypeHotReloadMaterial` 运行时着色器热重载 | `loom`、`loom-importer` |
| 外部游戏层 | 外部 | 物理、音频、网络、脚本、编辑器、业务逻辑 | 应用层自行组合 |

> **Publication status:** `loom-ui` and `loom-world` are currently **not part of the published library surface**. They remain in-tree for samples and internal validation, but their APIs, visuals, and dependencies are still experimental. `loom-field` stays design-only. `loom-prototype-shaders` is an **experimental convenience layer** (option `LOOM_BUILD_PROTOTYPE`): it is built by default and usable from samples, but is deliberately **not installed/exported** — it wraps the explicit API without changing it, and may evolve quickly. Its preset shaders are an opt-in convenience, not a built-in material/shader system, so it does not violate `02-LOOM-NON-GOALS.md` §5 (ADR-001/ADR-003): reflection is still absent and binding declarations remain explicit.

`loom-geometry` 的图元工厂统一返回 `Expected<MeshData, GeometryError>`；`PrimitiveSpec = std::variant<...>` 与 `makePrimitive` 是唯一分发入口，`primitiveType(spec)` 返回对应的 `PrimitiveType`。不再提供 `tryMake*`、扁平 `PrimitiveOptions` 或无 options 的 `triangle()` / `cube()`。

### 6.1 几何 / 场数据 / 大尺度世界的能力落位

> 本节中“几何”和“场数据”两列是设计边界：`loom-geometry` 已落地基础图元生成，`loom-field` 仍为设计稿；领域几何（导入/选择/测量/标注/剖切）与场数据暂不实现。

| 需求 | 核心提供 | 辅助库实现 |
| --- | --- | --- |
| 大坐标/大尺度世界 | RTC 渲染原点、相对坐标剔除 | 双精度世界、坐标转换 |
| 四视图/阴影/小地图 | 逐视图剔除上下文、多 viewport | 视图管理、相机、布局 |
| 几何边线/线框 | line/point 拓扑、stencil、depth bias | 边提取、隐藏线、选择描边 |
| 剖切 | 裁剪平面、封盖所需状态 | 剖面 UI、剖面线、封盖几何 |
| 拾取/测量 | ID buffer、回读、动态网格 | 三角/边界表示映射、BVH、测量 |
| 场数据体积 | 3D texture、compute、3D image view | transfer function、ray marching |
| 等值面/流线 | 动态网格、line/point 拓扑、compute | 等值面提取、流线积分、glyph |
| 地形 LOD | 动态网格、异步上传、逐视图剔除 | 四叉树、LOD 选择、裙边/接缝 |
| 文本/标注/色标 | 无 | `loom-text` / `loom-ui` |
| 输入/相机控制 | 最小窗口层 | `loom-input` / `loom-world` |
| 游戏逻辑/物理/音频 | 无 | 应用层或外部库 |

### 6.1.1 场景层采用 ECS

`loom-scene` 不提供 Node / SceneGraph API，实体/组件由 EnTT 承载。层级通过 `Parent` / `Children` 组件表达，变换、可见性、LOD、流式状态用 ECS 组件表达；系统负责变换传播、空间索引、剔除、LOD 选择、分页和 `RenderItem` 提取。

ECS 只替代“场景组织”，不替代以下能力：

- 双精度世界坐标与 RTC 转换；
- BVH / 四叉树 / 八叉树等空间索引；
- 分页、流式加载、LOD 调度；
- CAD/场数据的领域数据模型；
- 稳定实体 ID 与文档 ID 的映射。

因此，ECS 作为场景组织层是足够的；仅靠一个 ECS 库本身不够。

### 6.1.2 ECS 实现策略

**不新增通用 `loom_ecs` 库；需要的是 `loom-scene`。**

- 优先使用成熟 ECS（例如 EnTT 或 flecs）作为 `loom-scene` 的私有实现；
- `loom-scene` 公开头文件不暴露第三方 ECS 类型，只暴露场景层自己的实体 ID、组件视图与系统接口；
- 如果项目要求零第三方依赖，可以在 `loom-scene` 内部实现最小 ECS（稳定实体 ID、组件存储、查询、层级关系），但不追求通用 ECS 的完整功能；
- `loom` 核心不依赖 ECS，也不感知实体、组件或系统；
- ECS 的序列化、编辑器集成、网络同步属于应用层或外部工具，不进入 `loom-scene` 的核心职责。

### 6.2 子库优先级

优先级按“是否能支撑第一个可交付版本”排序，而不是按代码量。`P0*` 表示目标相关：如果当前产品不做该方向，可以后置。

| 优先级 | 子库 | 说明 |
| --- | --- | --- |
| P0 | `loom-scene` | 所有领域库的公共底座：层级/ECS、双精度世界、可见性、LOD、分页、`RenderItem` 提取 |
| P0 | `loom-text` | 标签、HUD、标注、色标；工具和游戏几乎都需要 |
| P0 | `loom-input` | 键盘/鼠标/手柄与动作映射；游戏与交互工具的基础 |
| P0 | `loom-importer` | 已存在；按资产格式需求扩展，保持“只导入、不解释业务” |
| P0* | `loom-world` | 大尺度世界/地形目标的第一优先级；不做地形可后置 |
| P1 | `loom-effex` | PBR/IBL、阴影、天空、大气、体积；先用基础材质，再逐步替换 |
| P1 | `loom-ui` | 面板、图表、复杂布局；有 `loom-text` 后逐步补 |
| P1* | `loom-animation` | 游戏动画运行时；只做静态模型或导入动画时可后置 |
| P2 | 外部游戏层 | 物理、音频、网络、脚本、编辑器；不属于 Loom 子库 |

`loom-geometry` 已提供基础图元生成；`loom-field` 当前只保留设计稿，不进入 P0/P1 排期，详见 §6.3。

**实施顺序**：

1. 先完成核心 P0 渲染能力（RTC、逐视图剔除、动态网格、异步上传、图元拓扑、管线状态、MSAA、3D/cubemap、ID buffer）。
2. 再做 `loom-input` + `loom-animation` + `loom-scene`，形成交互、动画与场景底座的第一个切片；`loom-text` 随后补齐。
3. 推进 `loom-world`（大尺度世界/地形）作为第一个领域库。
4. 补 `loom-effex` 与 `loom-ui`，提升画面与界面。
5. 按需补 `loom-animation`。
6. 最后接入外部游戏层；不要把它塞进核心或领域库。

### 6.3 设计稿与待扩展能力

`loom-field` 当前只保留边界设计，**不实现、不生成 target、不排期**；`loom-geometry` 已实现基础图元生成，领域几何能力按需扩展。恢复开发前必须重新确认需求、依赖和核心机制是否就绪。

| 子库 | 状态 | 恢复条件 |
| --- | --- | --- |
| `loom-geometry` | 已实现图元生成 | 领域几何能力（边线/选择/测量/标注/剖切）扩展时，先补核心 line/point 拓扑、stencil、depth bias、clip plane、ID buffer |
| `loom-field` | 设计稿（暂不开发） | 需要场数据/体积/等值面/流线时，先补核心 3D texture、R32F、MRT、动态网格、异步上传 |

------

## 7. 依赖矩阵

`✓` 表示允许直接依赖；空表示禁止。辅助库可以依赖比自己更低的辅助库，但不能反向。

| 库 | loom | import | effex | text | ui | input | anim | scene | world | manip | geometry | field |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| `loom` | — |  |  |  |  |  |  |  |  |  |  |  |
| `loom-importer` | ✓ | — |  |  |  |  |  |  |  |  |  |  |
| `loom-effex` | ✓ |  | — |  |  |  |  |  |  |  |  |  |
| `loom-text` | ✓ |  |  | — |  |  |  |  |  |  |  |  |
| `loom-ui` | ✓ |  |  | ✓ | — |  |  |  |  |  |  |  |
| `loom-input` | ✓ |  |  |  |  | — |  |  |  |  |  |  |
| `loom-animation` | ✓ | ✓ |  |  |  |  | — |  |  |  |  |  |
| `loom-scene` | ✓ |  |  |  |  |  |  | — |  |  |  |  |
| `loom-world` | ✓ |  | ✓ | ✓ |  |  |  | ✓ | — |  |  |  |
| `loom-manipulator` | ✓ |  |  |  |  | ✓ |  | ✓ |  | — |  |  |
| `loom-geometry` | ✓ | ✓ |  | ✓ | ✓ |  |  |  |  |  | — |  |
| `loom-field` | ✓ | ✓ | ✓ | ✓ | ✓ |  |  |  |  |  |  | — |
| `loom-prototype-shaders` | ✓ | ✓ |  |  |  |  |  |  |  |  |  |  |

约定：

- `loom-prototype-shaders` 只依赖核心与 `loom-importer`，是便利层：可选构建（`LOOM_BUILD_PROTOTYPE`，默认 ON），不参与 `LoomTargets` 导出，不得被核心或其它辅助库依赖。
- `loom-world` 对 `loom-effex` / `loom-text` 的依赖是可选的；不构建这些扩展时，地形仍可渲染基础材质。
- `loom-geometry` 已进入构建；`loom-field` 仍为设计稿，不参与当前构建。恢复 `loom-field` 开发时必须重新确认依赖。
- `loom-manipulator` 依赖 `loom` / `loom-input` / `loom-scene`；不依赖具体 UI 或渲染扩展。
- `loom-geometry` 不依赖 `loom-scene`；如果未来需要，必须先在 §7 显式加入并证明不形成环。
- `loom-field` 不依赖 `loom-scene`；分页/流式由 `loom-field` 自己的数据层或应用层负责。
- 任何辅助库都不得被 `loom` 依赖，包括测试和样例；样例可以依赖任意库。

------

## 8. 公开头文件、命名空间与命名

| 项 | 规则 |
| --- | --- |
| 目录布局 | 所有库位于 `loom/` 下：核心 `loom/loom/include` + `loom/loom/src`；辅助库 `loom/loom-<module>/include` + `loom/loom-<module>/src` |
| 核心头文件 | `loom/loom/include/loom/` 下的核心文件；`Loom.h` 只聚合核心 |
| 辅助头文件 | `loom/loom-<module>/include/loom_ext/<module>/...`；`loom-importer` 只公开 `include/loom/import/Import.h` |
| 核心命名空间 | `loom` |
| 辅助命名空间 | `loom::<module>`，例如 `loom::scene`、`loom::world`、`loom::geometry` |
| CMake 目标 | `loom-<module>`，别名 `loom::<module>` |
| 类型命名 | PascalCase；与 `09-LOOM-CODING-STYLE.md` 一致 |
| 宏前缀 | `LOOM_`；辅助库使用 `LOOM_<MODULE>_` |
| 公开聚合头 | 辅助库各自提供自己的聚合头，不塞进 `Loom.h` |

辅助库公开头文件不得重新定义核心类型；需要扩展时，优先在辅助库命名空间下新增类型，或通过核心的组合/回调完成。

### 8.1 目录布局

仓库根目录的 `loom/` 下按库拆分，每个库都是一个自包含目录：

```text
loom/
├── loom/
│   ├── CMakeLists.txt
│   ├── include/loom/...
│   └── src/...
├── loom-importer/
│   ├── CMakeLists.txt
│   ├── include/loom/import/Import.h
│   └── src/...
├── loom-animation/
│   ├── CMakeLists.txt
│   ├── include/loom_ext/anim/...
│   └── src/...
├── loom-input/
├── loom-scene/
├── loom-text/
├── loom-effex/
├── loom-world/
├── loom-manipulator/
├── loom-ui/
├── loom-prototype-shaders/   # experimental convenience layer (not exported)
├── samples/
├── test/
└── third_party/
```

`<loom/...>` 与 `<loom_ext/...>` 的 include 路径保持不变；变化只发生在物理位置与 `target_include_directories` 上。核心库的私有头保留在 `loom/loom/src/private/`，不进入公开 include 树。

------

## 9. 资源、数据与线程边界

| 对象 | 所有者 | 规则 |
| --- | --- | --- |
| GPU `Mesh` / `Texture` / `Buffer` / `Material` / `Pipeline` | 核心资源层 | 通过核心公开 API 创建、更新、释放 |
| CPU 场景 / ECS / 装配树 | 辅助库或应用层 | 核心不感知 |
| 双精度世界坐标 | 辅助库 | 每帧转换为 RTC 相对坐标 |
| 分页队列 / 瓦片缓存 / 线程池 | 辅助库 | 通过核心异步上传接口提交 GPU 工作 |
| 删除队列 / 帧同步 | 核心 | 辅助库不得自行销毁核心资源 |
| 资产解码后的 CPU 数据 | 辅助库 | 上传后可释放或进入缓存 |

线程规则：

- 核心的 GPU 资源创建/销毁与命令提交遵循核心同步契约；
- 辅助库可以在工作线程解码/生成 CPU 数据，但上传与资源创建通过核心提供的线程安全接口或主线程提交；
- 辅助库不得绕过核心直接对核心资源调用 Vulkan；
- 需要原生 Vulkan 时，只能通过 `EscapeHatch`，并把责任限制在辅助库适配层。

------

## 10. 精度与坐标边界

大尺度世界即使不做影像/GIS，也需要跨区域的坐标精度；工程装配与仿真模型同理。

建议的统一模型：

1. 辅助库维护 `double` 世界坐标与 `double` 包围盒；
2. 每帧选择 `origin`（相机位置或相机附近网格点）；
3. 辅助库把世界坐标转换为 `world - origin` 的 float 变换；
4. 核心只看到相对坐标；
5. 剔除、阴影、拾取、后处理都使用同一 origin；
6. 需要高深度精度时，核心提供 reverse-Z 或 log depth 的投影约定。

这条边界要求核心至少提供：

- 渲染原点注入；
- 相对坐标的相机/视图矩阵；
- 逐视图剔除上下文；
- 可选的 reverse-Z/log depth 支持。

具体类型名与字段由 `07-LOOM-DATA-CONTRACTS.md` 和 ADR 定义，本文档不提前发明 API。

------

## 11. CMake 与构建规则

- 默认 `LOOM_BUILD_SHARED_LIBS=ON`：`loom`、`loom-importer` 与所有辅助库构建为动态库；关闭该选项时回退静态库。Windows 使用 `WINDOWS_EXPORT_ALL_SYMBOLS` 导出符号。
- 纯头文件辅助库（input/anim/scene/text/effex/world）在动态库模式下保留一个锚点 `.cpp` 以生成 DLL；公开 API 仍以头文件内联/模板为主。
- 每个库的 `CMakeLists.txt` 位于 `loom-<module>/` 根目录，源码使用相对该目录的路径。
- 核心目标 `loom` 只链接第三方与平台依赖；不得链接任何辅助库。
- 辅助库目标以 `loom-<module>` 命名，别名 `loom::<module>`，链接核心和 §7 允许的依赖。
- 每个辅助库提供独立 CMake 选项，例如 `LOOM_BUILD_IMPORT`、`LOOM_BUILD_GEOMETRY`、`LOOM_BUILD_SCENE`、`LOOM_BUILD_WORLD`。`loom-field` 仍处于设计稿阶段，不生成 target、不提供构建选项；恢复开发时再补 `LOOM_BUILD_FIELD`。`loom-prototype-shaders` 使用 `LOOM_BUILD_PROTOTYPE`（默认 ON），并通过 `loom_compile_shaders` 把预设 GLSL 编译为随构建产出的 SPIR-V。
- 辅助库的 samples 与 tests 也按模块拆分，避免打开某个领域库时被迫构建其他领域的示例。
- 安装/导出时，核心与辅助库使用独立 export set；应用可以选择只依赖核心。
- 依赖检查至少覆盖：
  - 核心源文件/头文件不 include 辅助库；
  - CMake target 图无环；
  - 核心测试不链接辅助库（`loom-geometry` 仅限图元/Renderer 集成测试的显式例外）；
  - `Loom.h` 不 include 辅助库聚合头。

------

## 12. 验收与检查

新增或修改库边界时，至少通过以下检查：

| 检查 | 方式 |
| --- | --- |
| 核心不依赖辅助库 | 头文件 include 扫描 + CMake target 依赖检查 |
| 辅助库依赖符合 §7 | CMake 配置期检查或 CI 脚本 |
| 核心契约测试只依赖核心 | `test/CMakeLists.txt` 目标依赖检查 |
| 辅助库有领域到 `RenderItem` 的集成测试 | 各模块测试目录 |
| 公开类型只在核心契约中定义 | `tools/doc_check` + 代码评审 |
| 文档引用、ADR、章节有效 | `python tools/doc_check/doc_check.py` |
| 构建可选性 | 关闭某辅助库后核心与其余库构建通过 |

建议把“核心 include 辅助库”和“辅助库循环依赖”做成 CI 硬错误，而不是代码评审约定。

------

## 13. 演进规则

### 13.1 新增辅助库

新增辅助库前，先回答：

1. 它是否只服务某个领域？
2. 它是否可以在核心公开接口上实现？
3. 它依赖哪些下层库？是否形成环？
4. 不构建它时，核心是否仍然完整？
5. 它是否有独立的契约/集成测试？

四个问题中任一不满足，不应新增库，而应调整现有边界。

### 13.2 能力上收

按 R13 执行：至少两个独立辅助库需要、无法通过核心公开接口优雅实现、符合“核心只做渲染机制”、走 ADR、更新契约与本文档。

### 13.3 能力下沉

按 R14 执行：领域语义、文件格式、业务状态、单应用特化能力下沉到辅助库。核心只保留机制。

### 13.4 废弃与迁移

- 辅助库可以比核心更快演进；核心 API 的破坏性变更按 `02-LOOM-NON-GOALS.md` 的 1.0 前规则处理。
- 辅助库迁移到新边界时，保留一个弃用周期；不得让核心为了兼容辅助库而引入领域类型。
- 删除辅助库时，核心不得留下对该库的测试、样例或头文件引用。

------

## 14. 与现有文档的关系

| 文档 | 关系 |
| --- | --- |
| `01-LOOM-PHILOSOPHY.md` | 本文档服从“场景是数据、渲染是工作图”“给选择不给决定”“默认值 + 逃生舱”等原则 |
| `02-LOOM-NON-GOALS.md` | 本文档把“不做全功能引擎、不做跨 API、不内置 shader”落实为库边界 |
| `05-LOOM-ARCHITECTURE.md` | 本文档补充“跨库分层”；核心内部分层仍以 05 为准 |
| `06-LOOM-CHOICE-POINTS.md` | 策略点属于核心；辅助库不得新增核心策略点，除非走 ADR |
| `07-LOOM-DATA-CONTRACTS.md` | 公开渲染类型与契约的唯一来源；本文档不定义新类型 |
| `09-LOOM-CODING-STYLE.md` | 命名、pimpl、接口约束仍按 09 执行 |
| `adr/` | 改变核心/辅助库边界或公开 API 时，必须新增或更新 ADR |

------

## 15. 一句话总结

**核心库只提供“画”的机制，辅助库提供“画什么”和“为什么画”。** 依赖只能从辅助库指向核心；双精度世界留在辅助库，RTC 相对坐标进核心；领域语义、资产格式、场景/地形/文本/输入/游戏逻辑全部在核心之外。
