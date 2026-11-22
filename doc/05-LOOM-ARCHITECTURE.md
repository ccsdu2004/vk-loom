# 05. Loom 架构与依赖规则

> 本文档定义**分层、依赖方向、依赖规则与文件布局**。
>
> 公开类型的唯一来源是 `07-LOOM-DATA-CONTRACTS.md`；策略清单、兼容性矩阵与预设 Profile 的唯一来源是 `06-LOOM-CHOICE-POINTS.md`。**本文档不再复制任何头文件草案**，避免同一类型在多处定义后发生漂移（历史问题见 §7）。

------

## 1. 分层图

```
┌─────────────────────────────────────────────┐
│ 应用层（使用者代码）                          │
│  - 场景组织（树/ECS/扁平数组，由使用者决定）    │
│  - 业务逻辑、输入、动画驱动                    │
└──────────────────┬──────────────────────────┘
                   │ 只依赖 loom:: 公开头文件
┌──────────────────▼──────────────────────────┐
│ 门面层                                        │
│  - App（L3）/ Renderer（L2）                   │
│  - Profile / FrameContext                     │
│  - 策略胶水层（组合策略、兼容性校验、时间线注入） │
└──────────────────┬──────────────────────────┘
                   │
┌──────────────────▼──────────────────────────┐
│ 渲染调度层                                    │
│  - RenderGraph（定义 / 编译 / 执行）           │
│  - 策略接口：Sync / Lifetime / Submit /        │
│    Backend / Allocator / Cull /               │
│    CommandPool / Present                       │
│  - SubmitContext（策略访问帧内数据的唯一通道）   │
│  - 契约测试框架                                │
└──────────────────┬──────────────────────────┘
                   │
┌──────────────────▼──────────────────────────┐
│ 资源层                                        │
│  - Buffer / Image / ImageView / Sampler       │
│  - DescriptorSetLayout / Pool / Set           │
│  - Pipeline / PipelineLayout / Material       │
│  - 所有权语义：Owned / View / Borrowed /       │
│    Shared / ExternalSemaphore                 │
│  - DeletionQueue（参数化 retire_value）        │
│  - ResourceManager（统一创建 + 队列驱动）       │
└──────────────────┬──────────────────────────┘
                   │
┌──────────────────▼──────────────────────────┐
│ 设备层                                        │
│  - Device（Instance / Surface / 物理逻辑设备） │
│  - SwapChain（创建、重建、获取、呈现）          │
│  - FrameSync（时间线 / fence，由策略实现）      │
└──────────────────┬──────────────────────────┘
                   │
┌──────────────────▼──────────────────────────┐
│ 平台层                                        │
│  - Window（GLFW）                             │
│  - Vulkan 加载器                              │
│  - 系统 API                                   │
└─────────────────────────────────────────────┘
```

------

## 2. 关键依赖边

| 边 | 方向 | 说明 |
| --- | --- | --- |
| `App / Renderer → RenderGraph` | 向下 | 门面持有图 |
| `Renderer → Profile` | 向下 | 创建时接管策略所有权 |
| `RenderGraph → SyncPolicy` | 向下 | 策略被图调用，不反向 |
| `RenderGraph → SubmitPolicy` | 向下 | 通过 `SubmitContext` 传入 items，不传 `Renderer` |
| `SyncPolicy → FrameSync` | 向下 | 策略通过设备层的 `FrameSync` 实现同步 |
| `LifetimePolicy → DeletionQueue` | 向下 | 只注入 `retire_value`，**不查询**同步状态 |
| `SubmitPolicy → SubmitContext` | 向下 | 策略读取 `Material` / `RenderItem`，不修改 |
| `Material → Pipeline` | 向下 | `Material` 持有 `PipelineHandle` |

------

## 3. 依赖规则（强制，代码评审 + CI 检查）

| 规则 | 内容 | 违反示例 |
| --- | --- | --- |
| **R1** | 依赖只能向下，不允许向上或横向 | 资源层 include 渲染调度层的头文件 |
| **R2** | 跨层通信只能通过公开接口，不允许直接访问实现类 | `loom::RenderGraph` 直接持有 `DeviceImpl*` |
| **R3** | 实现类（`*Impl`）只能被同层或下层使用，不得出现在公开头文件中 | 公开头文件里出现 `class DeviceImpl` 前向声明 |
| **R4** | 策略实现只能依赖策略接口定义的上下文，不得依赖具体策略。**CI 强制**：`src/policy/` 下禁止 include 其他策略的 `*_policy_impl.h` | `GpuDrivenSubmit` 里 `dynamic_cast<TimelineSyncPolicy*>` |
| **R5** | 应用层需要原生 Vulkan 时必须通过 `escape_hatch()`（`include/loom/EscapeHatch.h`），不得直接 include `<vulkan/vulkan.h>` | 使用者代码绕过框架直接 `vkCreateBuffer` |
| **R6** | `DeletionQueue` 只能被参数化 `retire_value` 驱动，**不得查询**同步状态 | `DeletionQueue::process()` 内部调用 `SyncPolicy::current_timeline()` |
| **R7** | 策略只能通过 `FrameContext` / `SubmitContext` 访问帧内状态，**不得持有 `Renderer` 或 `RenderGraph`** | `SubmitPolicy` 保存 `Renderer*` 以便查询 items |
| **R8** | 公开类型只能定义在 `07-LOOM-DATA-CONTRACTS.md` 指定的头文件中；架构/指南文档不得重新定义 API | 在架构文档里另写一份 `Material` 头文件 |

**CI 手段**：

- R1–R3：`tools/layer_check` 解析 include 图与公开头文件符号。
- R4：`src/policy/` 的 include 白名单。
- R5：对使用者样例 grep `<vulkan/vulkan.h>`。
- R7：策略头文件只允许前向声明 `Renderer` / `RenderGraph` 且禁止成员指针。
- R8：文档代码块中的 `loom::Type` 与契约索引由 `tools/doc_check` 比对。

------

## 4. 文件布局

```
loom/
├── CMakeLists.txt
├── third_party/                  # 依赖层，见 third_party/README.md
│   ├── CMakeLists.txt
│   ├── glm/                      # vendored 0.9.9.9
│   ├── stb/                      # vendored stb_image 2.12
│   ├── tinyobjloader/            # vendored 2.0.0
│   ├── ktx/                      # vendored libktx 3.0（reader 子集）
│   ├── googletest/               # vendored GoogleTest 1.18.0（测试）
│   └── glfw/                     # vendored GLFW 3.5.1 WIN64 静态库
├── include/loom/                 # 公开头文件
│   ├── Loom.h                    # 聚合头：App / Renderer / RenderGraph / RenderItem / Profile
│  ├── LoomImport.h             # import 聚合头：Import facade / Obj / Gltf / Image / Ktx
│   ├── Predef.h                  # 统一前置声明（所有跨模块 class/struct/模板）
│   ├── Error.h                   # Error / Expected
│   ├── DeletionQueue.h           # 延迟删除队列
│   ├── App.h
│   ├── Renderer.h
│   ├── Window.h
│   ├── Camera.h
│   ├── RenderItem.h
│   ├── MeshData.h
│   ├── Mesh.h
│   ├── BoundingBox.h
│   ├── Material.h
│   ├── ResourceHandle.h
│   ├── RenderGraph.h
│   ├── FrameContext.h
│   ├── EscapeHatch.h            # R5 的唯一原生入口
│   ├── Profile.h
│   ├── builtin/
│   │   └── Meshes.h
│   ├── policy/
│   │   ├── SyncPolicy.h
│   │   ├── LifetimePolicy.h
│   │   ├── SubmitPolicy.h
│   │   ├── BackendPolicy.h
│   │   ├── AllocatorPolicy.h
│   │   ├── CullPolicy.h
│   │   ├── CommandPoolPolicy.h
│   │   └── PresentPolicy.h
│   └── internal/                 # 不进入 Loom.h
│       ├── ExternalSemaphore.h
│       ├── FrameContextState.h
│       ├── ResourceFactory.h
│       └── ResourceManager.h
├── src/
│   ├── platform/                 # Window / 原生平台适配
│   ├── device/
│   ├── resource/
│   ├── graph/
│   └── policy/                   # Sync / Lifetime / Cull 等内置实现
├── samples/
│   ├── glfw_window/              # 依赖 smoke test：直接使用 GLFW
│   └── loom_window/              # 使用 loom::Window 创建窗口
├── test/
│   ├── contract/                 # 契约测试，条款编号 → TEST 映射
│   ├── integration/
│   └── samples/                  # 04 三份样例 + 08（实现后）的编译/运行测试
├── tools/
│   ├── graph_export/
│   ├── layer_check/
│   └── doc_check/
└── doc/
    ├── 01-LOOM-PHILOSOPHY.md         # 设计原则
    ├── 02-LOOM-NON-GOALS.md          # 明确的非目标
    ├── 03-LOOM-CHOOSING-YOUR-PATH.md # L3 / L2 / L1 导览
    ├── 04-LOOM-HELLOWORLD.md         # 验收样本
    ├── 05-LOOM-ARCHITECTURE.md       # 本文档
    ├── 06-LOOM-CHOICE-POINTS.md      # 策略、兼容性矩阵、Profile
    ├── 07-LOOM-DATA-CONTRACTS.md     # 公开类型与契约（唯一来源）
    ├── 08-LOOM-LARGESCENE.md         # 规模验收样本（可编译子集）
    ├── 09-LOOM-CODING-STYLE.md       # 命名、格式与接口约束
    ├── 10-LOOM-LIBRARY-STRUCTURE.md  # 核心/辅助库拆分与依赖边界
    ├── 11-LOOM-UI.md                 # UI 辅助库设计（基于 uwe::ui 移植）
    └── adr/
        └── README.md              # ADR-001..018 索引
```

本节只描述 `loom` 核心库内部的目录布局；核心库与 `loom-importer`、`loom-effex`、`loom-scene`、`loom-world`、`loom-geometry`、`loom-field` 等辅助库的拆分原则、依赖矩阵与构建规则见 `10-LOOM-LIBRARY-STRUCTURE.md`。

`loom-geometry` 的图元工厂统一返回 `Expected<MeshData, GeometryError>`，并以 `PrimitiveSpec`（`std::variant`）与 `makePrimitive` 作为唯一分发入口；不再提供 `tryMake*`、扁平 `PrimitiveOptions` 或无 options 的 `triangle()` / `cube()`。

**依赖来源**：`glm` / `stb_image` / `tinyobjloader` / `libktx` 以源码 vendored 在 `third_party/`；GLFW 3.5.1 的 Windows 64-bit 静态库 vendored 在 `third_party/glfw`；VMA 优先使用 Vulkan SDK 的 `Include/vma`，系统找不到时由 CMake FetchContent 拉取；Vulkan 来自使用者安装的 SDK。目标名与版本表见 `third_party/README.md`。

------

## 5. 公开类型归属

公开类型的定义位置以契约文档为准。架构评审时按此表检查“是否在多处重新定义”：

| 类型 | 唯一定义位置 |
| --- | --- |
| 所有跨模块前置声明 | `include/loom/Predef.h`（只声明，不定义） |
| `VertexFormat` / `VertexLayout` / `BoundingBox` / `MeshData` | `07-LOOM-DATA-CONTRACTS.md` §1 |
| `MaterialDesc` / `Material` / `BlendMode` / `CullMode` | §2、§3.3（`Material.h`） |
| `Mesh` | §3.3（`Mesh.h`） |
| `RenderItem` / `MeshHandle` / `MaterialHandle` / `OwnedResource` / `ResourceView` | §3、§5 |
| `Window` / `Camera` / `FrameParams` / `FrameContext` / `CommandBuffer` / `EscapeHatch` | §4 |
| `NativeWindowHandle` / `NativeSemaphoreHandle` / `NativeCommandBuffer` / `NativeDevice` | §4.1 / §4.5（opaque） |
| `Error` / `Expected` / `DeletionQueue` / `ExternalSemaphore` | §5 |
| `ResourceManager` | §5.5（`src/private/loom/internal/ResourceManager.h`，不进入 `Loom.h`） |
| `Renderer` / `App` | §6 |
| `SubmitContext` / `PassBuilder` / `RenderGraph` / `TextureDesc` / `DepthDesc` / `BufferDesc` | §7 |
| `Profile` | §8 |
| 8 个策略接口 | `06-LOOM-CHOICE-POINTS.md` §2 + `include/loom/policy/*.h` |
| `SyncPolicy` / `FrameSync` / `FrameSignal` | §9（`policy/SyncPolicy.h`；外部同步由 `createExternalSyncPolicy()` 构造，依赖 `include/loom/ExternalSemaphore.h`） |
| `LifetimePolicy` / `LifetimeToken` | §9（`policy/LifetimePolicy.h`；内置实现由 `createAutoLifetimePolicy()` / `createManualLifetimePolicy()` 构造） |

------

## 6. 文档地图与冻结门槛

| 文档 | 读者 | 作用 |
| --- | --- | --- |
| `04-LOOM-HELLOWORLD.md` | 所有人 | 验收样本；必须能对着契约编译 |
| `03-LOOM-CHOOSING-YOUR-PATH.md` | 使用者 | 判断从 L3 / L2 / L1 哪一层开始 |
| `01-LOOM-PHILOSOPHY.md` | 所有人 | 设计原则，冲突时的裁决依据 |
| `02-LOOM-NON-GOALS.md` | 所有人 | 明确不做什么 |
| `06-LOOM-CHOICE-POINTS.md` | L1 | 策略契约、兼容性矩阵、Profile |
| `07-LOOM-DATA-CONTRACTS.md` | L1 / 实现者 | 公开类型与契约（唯一来源） |
| `05-LOOM-ARCHITECTURE.md` | L1 / 实现者 | 分层与依赖规则（本文档） |
| `08-LOOM-LARGESCENE.md` | L1 / 实现者 | 规模验收样本（可编译子集；G1 ~ G6 已关闭，见 07 §13.3） |
| `09-LOOM-CODING-STYLE.md` | 实现者 | 命名、格式、接口约束与迁移规则 |
| `10-LOOM-LIBRARY-STRUCTURE.md` | 实现者 / 集成者 | 核心与辅助库的职责边界、依赖矩阵与构建规则 |
| `11-LOOM-UI.md` | UI 实现者 / 集成者 | `loom-ui` 的移植设计、渲染/文本/输入/资源适配与验收 |
| `adr/` | 实现者 | 决策及其论证 |

**冻结门槛**（全部满足才可进入“纯虚头文件 + 契约测试”阶段）：

1. `04-LOOM-HELLOWORLD.md` 的三份样例能对着 stub 头文件编译；
2. 契约文档中的每条契约都有 TEST 或 `static_assert`，例外条目已显式登记；
3. 公开类型只在上表指定位置定义；
4. 兼容性矩阵中的每个非法组合都有对应错误路径；
5. `adr/` 中不存在“待拍板”条目（`python tools/doc_check/doc_check.py --frozen` 通过）。

------

## 7. 同步记录

2026-10-30：本文档删除原先内嵌的 `06-LOOM-CHOICE-POINTS.md` 与“核心头文件草案”两节，改为指向独立文档与契约；同时修正 Profile 数量、Renderer 签名、`DeletionQueue`、`Material`、`SubmitContext`、`escape_hatch()` 等漂移。决议摘要见 `07-LOOM-DATA-CONTRACTS.md` §14 与 `adr/README.md`。

2026-10-31：ADR-014 / ADR-015 关闭 `08` G5 / G6。`PassBuilder` 新增 `write_swapchain()` 与 `submit_items(override_material)`；`SubmitContext` 增加 `override_material`；无新增公开类型，公开类型归属不变。

2026-10-31：ADR-017 删除 `CommandBuffer::bind_pipeline`，`bind_material` 同时绑定 pipeline 与 descriptor set；`07` §4.1 补齐 `NativeWindowHandle` 的 opaque 定义与所有权契约；`06` §2.6 明确剔除使用 `Renderer` 注册的默认相机。

2026-10-31：ADR-018 采用 camelCase 方法命名；`Window` 的 `isOpen` / `pollEvents` / `nativeHandle` 已迁移；新增 `09-LOOM-CODING-STYLE.md`，其余契约按模块迁移。

2026-10-31：ADR-019 明确 pimpl 使用范围；`Window` 改为 `std::unique_ptr<Impl>`，GLFW user pointer 指向稳定的 `Impl`，move 不再重绑。

2026-10-31：实现 `BoundingBox` / `MeshData` / `Camera` 数据契约与 `data_contract` 测试；C++ 源/头文件改为 PascalCase（`BoundingBox.h`、`MeshData.h`、`Camera.h`），目录名保持 snake_case。

2026-10-31：实现资源所有权与 `DeletionQueue`（`ResourceHandle.h` / `DeletionQueue.h` / `src/private/loom/internal/ResourceManager.h`）与 `resource_contract` 测试。

2026-10-31：实现 `ExternalSemaphore`（`include/loom/ExternalSemaphore.h`）与 `EscapeHatch.h` 的 opaque `Native*` 句柄；`notifyDestroyed` / `onFrameSubmitted` 迁移到 camelCase，并补充 `resource_contract` 契约测试。

2026-10-31：冻结 `SyncPolicy` 接口（`include/loom/policy/SyncPolicy.h`），实现借用外部信号量的 `ExternalSyncPolicy`，新增 `sync_policy_contract` 测试。

2026-10-31：冻结 `LifetimePolicy` 接口（`include/loom/policy/LifetimePolicy.h`），实现 `AutoLifetimePolicy` / `ManualLifetimePolicy`，新增 `lifetime_policy_contract` 测试与 `InvalidLifetimeToken` 错误码。

2026-10-31：新增 `include/loom/Predef.h` 统一跨模块前置声明；`ResourceHandle.h` / `policy/SyncPolicy.h` 改为引用它，细则写入 `09` §4。

2026-10-31：集成 vendored GoogleTest 1.18.0（`loom::gtest`），`test/` 契约测试改用 `TEST` / `ASSERT_TRUE` 并由 `gtest_discover_tests` 注册到 CTest；移除自建 `TestFramework.h`。

2026-10-31：实现 `RenderItem` / `MaterialDesc` / `FrameParams` 与最小 `Mesh` / `Material`（`RenderItem.h` / `Material.h` / `Mesh.h` / `FrameContext.h`）；句柄别名集中到 `ResourceHandle.h`，内部构造走 `src/private/loom/internal/ResourceFactory.h`；新增 `render_contract` 测试。

2026-10-31：实现 `FrameContext` 只读接口与 `CullPolicy`（`policy/CullPolicy.h` 的 `NoneCullPolicy` / `FrustumCullPolicy`）；新增 `cull_policy_contract` 测试。

2026-10-31：审查修整：`FrameContextState` 移入 `internal/` 供 Renderer 构造；`CullPolicy` 改为输出可见索引以复用缓冲；`Material::setUniform` 校验声明长度；`FrameParams` 默认单位矩阵；外部信号量回调用递归锁串行化。

2026-10-31：ADR-020：策略具体实现移入 `src/policy/`，公开头文件只保留接口与 `create*Policy()` 工厂；契约测试改用工厂。

2026-10-31：实现 `loom::Window`（GLFW 后端，`include/loom/Window.h` + `src/platform/WindowGlfw.cpp`）；`width/height` 返回 framebuffer 像素尺寸；新增 `test/contract/WindowContract.h` 与 CTest 入口。
