# 06. Loom 选择点：策略、兼容性矩阵与 Profile

> 本文档定义 **8 个策略点**的接口契约、**兼容性矩阵**与 **4 个预设 Profile**。
>
> 公开类型（`FrameContext`、`SubmitContext`、`RenderItem`、`Material`、`DeletionQueue` 等）以 `07-LOOM-DATA-CONTRACTS.md` 为准；分层与依赖规则以 `05-LOOM-ARCHITECTURE.md` 为准。本文档不重复定义这些类型。

------

## 2.0 兼容性矩阵

`Profile` 是纯数据 struct，**自身不做校验**。以下校验在 `Renderer::create` 与每次 `set_*_policy` 时执行，非法组合返回 `InvalidPolicyCombination`。

| 组合 | 合法性 | 原因 / 处理 |
| --- | --- | --- |
| `TimelineSyncPolicy` + `GpuDrivenSubmitPolicy` | 允许 | 时间线提供帧粒度安全 |
| `FenceArraySyncPolicy` + `GpuDrivenSubmitPolicy` | 降级（警告） | GPU 驱动提交建议用时间线；允许运行但性能损失 |
| `ExternalSyncPolicy` + `AutoLifetimePolicy` | 拒绝 | 外部同步下无法推断资源安全销毁点 |
| `ExternalSyncPolicy` + `ManualLifetimePolicy` | 允许 | 销毁点由使用者显式给出 |
| `LegacyRenderPassBackend` + 多 subpass 的 `AutoLifetimePolicy` | 拒绝 | 子通道特性与自动别名冲突 |
| `GpuDrivenSubmitPolicy` + `NoneCullPolicy` | 降级（警告） | 不剔除会削弱 GPU 驱动的收益 |
| `GpuDrivenSubmitPolicy` + 后端不支持 compute pass | 拒绝 | 需要 `BackendPolicy::supports_compute_passes()` |
| `GpuCullPolicy` + 后端不支持 compute pass | 拒绝 | 同上 |
| `ManualLifetimePolicy` + `AutoLifetimePolicy` 同时启用 | 拒绝 | 生命周期策略互斥 |
| `ExternalSyncPolicy` + `ExternalSemaphore` | 允许 | 外部同步对象的唯一合法宿主 |

**校验时机**：

- `Renderer::create(window, profile)`：校验整个组合，失败返回 `Expected<Renderer, Error>`。
- `Renderer::set_*_policy(...)`：校验替换后的组合；帧中间调用返回 `PolicyChangeMidFrame`，组合非法返回 `InvalidPolicyCombination`。
- 设备能力不足（如无 timeline semaphore / dynamic rendering / compute 队列）由**默认策略内部回退**，不视为非法组合；回退必须打警告并可通过 `Profile` 查询实际实现。`GpuDrivenSubmitPolicy` / `GpuCullPolicy` 在设备没有 compute 队列时保留 CPU fallback；只有 `BackendPolicy::supportsComputePasses()` 为 false 的组合会在 `Renderer::create` 返回 `InvalidPolicyCombination`（§2.9）。

------

## 2.1 SyncPolicy（同步策略）

| 项 | 内容 |
| --- | --- |
| 接口 | `loom::SyncPolicy` |
| 内置实现 | **`TimelineSyncPolicy`（默认，Vulkan 1.2+）**、`FenceArraySyncPolicy`、`ExternalSyncPolicy` |
| 契约 | ① `createFrameSync` 返回的对象在 `destroyFrameSync` 之前有效；② `submitAndSignal` 返回可被等待的时间线值/信号量；③ 不得在 `destroyFrameSync` 之外销毁同步对象；④ 同一帧的 `waitForFrame` 必须在 `submitAndSignal` 之后调用；⑤ **只管理自身的同步对象**，不触碰资源层资源；⑥ 通过 `FrameContext` 暴露本帧时间线值，不得让 `SubmitPolicy` 直接持有 `SyncPolicy` 指针；⑦ `ExternalSyncPolicy` 不拥有外部信号量，外部销毁前必须 `notifyDestroyed()`；⑧ `ExternalSyncPolicy` 的构造必须接收有效的 `ExternalSemaphore&`，策略只持有引用、不拥有；`notifyDestroyed()` 后不得再访问 |
| 能力查询 | `supportsTimeline()` / `supportsExternalInjection()` |
| 构造 / 注入 | `createExternalSyncPolicy(ExternalSemaphore&)`；信号量由使用者拥有，必须比策略活得长；与 `ManualLifetimePolicy` 组合（2.0） |
| 与胶水层 | 每帧把 `timeline_value` 写入 `FrameContext` 与 `ResourceManager::currentRetireValue()` |

`policy/SyncPolicy.h` 只前向声明 `ExternalSemaphore`；完整定义在 `include/loom/ExternalSemaphore.h`，不进入 `Loom.h`。使用 `ExternalSyncPolicy` 时必须显式 include 两者。

## 2.2 LifetimePolicy（资源生命周期策略）

| 项 | 内容 |
| --- | --- |
| 接口 | `loom::LifetimePolicy` |
| 内置实现 | **`AutoLifetimePolicy`（默认，依赖分析 + 时间线延迟删除）**、`ManualLifetimePolicy`、`RefCountLifetimePolicy` |
| 契约 | ① `acquire` 返回的句柄在 `retire` 之前保证有效；② 同一句柄不得被 acquire 两次；③ `retire` 后框架不再使用该句柄；④ 资源只能在 GPU 时间线越过所有 `retire_value` 后销毁；⑤ **只管理资源层的资源**，不触碰同步对象；⑥ `collectGarbage` 之外不得销毁任何资源；⑦ **不得查询 `SyncPolicy` 的状态**，时间线值由胶水层经 `ResourceManager::currentRetireValue()` 注入 |
| 组合约束 | 与 `ExternalSyncPolicy` + `AutoLifetimePolicy` 不兼容；与 `ManualLifetimePolicy` 可组合（见 2.0） |
| 与所有权的关系 | `AutoLifetimePolicy` 只管理框架拥有的资源；`BorrowedResource` / `SharedResource` / `ExternalSemaphore` 不走此策略 |

`AutoLifetimePolicy` 的依赖分析由 `Renderer` 的提交/图执行阶段完成；策略本身只做 token 跟踪与延迟销毁，`retire` 的调用时机由框架决定。`ManualLifetimePolicy` 由使用者显式 retire；`OwnedResource` 析构只把 token/删除器交给 `ResourceManager`，显式 retire 通过把 owner 移动赋值为空 owner 完成，未显式 retire 的资源在 `Renderer` 销毁时释放。`RefCountLifetimePolicy` 的共享引用语义仍不接入 `Texture` / `Buffer`（[ADR-023]）。

## 2.3 SubmitPolicy（绘制提交策略）

| 项 | 内容 |
| --- | --- |
| 接口 | `loom::SubmitPolicy` |
| 内置实现 | **`CpuSortedSubmitPolicy`（默认）**、`IndirectSubmitPolicy`、`GpuDrivenSubmitPolicy`、`ImmediateSubmitPolicy`（每 item 立即发 draw，不做排序） |
| 输入 | `const SubmitContext&`（`command_buffer` / `frame_params` / `frame` / `items` / `override_material`），见契约 §7.0 |
| 契约 | ① 输入是 `SubmitContext`，items 已由 `CullPolicy` 过滤；② 不得假设描述符绑定模型；③ 输出命令必须可在当前 `CommandBuffer` 中录制；④ 不得持有跨帧的 `RenderItem` 引用或 `SubmitContext` 引用；⑤ **由 `RenderGraph` 内部调用**，不直接暴露给 `Renderer`，也不得持有 `Renderer` / `RenderGraph` 指针；⑥ 对每个 `RenderItem`，必须在绘制前把 `world_transform` 写入材质声明的逐 item binding（默认 binding **1**，大小 `sizeof(glm::mat4)`）；材质未声明时跳过并记录警告；⑦ **必须遵守 `SubmitContext::override_material`** [ADR-015]：非空时整批绑定它并忽略 `item.material`，空视图时使用 `item.material`；覆盖不改变 items 的数量或顺序；⑧ 每次 draw 前绑定 `item.mesh` 的 vertex/index buffer，并把 `Mesh::vertexLayout()` 传给 layout-aware 的 `bindMaterial` [ADR-021] |
| 组合约束 | 需要 `RenderItem` 提供 `bounds` 和 `sort_key`；`GpuDrivenSubmitPolicy` 需要 `BackendPolicy::supports_compute_passes()` |
| 绑定模型 | 逐对象绑定、bindless 数组索引都是本策略的内部实现；`Material::bindings()` 提供已解析值，`SubmitPolicy` 负责落实到 `VkWriteDescriptorSet`。绑定哪个材质由 `SubmitContext::override_material` 决定（ADR-015） |

**逐 item binding 约定** [ADR-016]：内置策略的构造函数接受可选的 `per_item_transform_binding`（默认 `1`），用于与 shader 约定对齐；材质必须在 `MaterialDesc::uniform_buffers` 中声明同一 binding。该约定不改变 `MaterialDesc` 的声明方式，也不新增公开类型。使用者不得对该 binding 调用 `Material::setUniform`；策略写入的值覆盖它。`SubmitContext::override_material` [ADR-015] 非空时，`world_transform` 写入覆盖材质。

## 2.4 BackendPolicy（渲染后端策略）

| 项 | 内容 |
| --- | --- |
| 接口 | `loom::BackendPolicy` |
| 内置实现 | **`DynamicRenderingBackend`（默认，Vulkan 1.3+）**、`LegacyRenderPassBackend` |
| 契约 | ① 对 `RenderGraph` 暴露统一的 pass 声明 API；② 不得让使用者感知底层差异；③ 后端切换不得要求修改 pass 声明 |
| 能力查询 | `supports_compute_passes()` / `supports_subpass_input()` |
| 回退 | 设备不支持动态渲染时，`DynamicRenderingBackend` 按明确规则回退到 `LegacyRenderPassBackend` 并记录警告 |
| 验证 | 设置 `LOOM_FORCE_LEGACY_RENDER_PASS=1` 可强制走 legacy render pass，用于本地/CI 回归 |

## 2.5 AllocatorPolicy（内存分配策略）

| 项 | 内容 |
| --- | --- |
| 接口 | `loom::AllocatorPolicy` |
| 内置实现 | **`VmaAllocatorPolicy`（默认）**、`CustomAllocatorPolicy`、`ExternalMemoryPolicy` |
| 契约 | ① 分配失败必须返回错误码，不得崩溃；② `free` 后不得再访问；③ 必须满足 Vulkan 对齐要求 |
| 说明 | 只服务资源层的创建/销毁，不决定资源何时可销毁（那是 `LifetimePolicy` 的职责） |

## 2.6 CullPolicy（可见性/剔除策略）

| 项 | 内容 |
| --- | --- |
| 接口 | `loom::CullPolicy` |
| 内置实现 | **`FrustumCullPolicy`（默认，CPU 视锥剔除）**、`NoneCullPolicy`、`GpuCullPolicy`（与 `GpuDrivenSubmitPolicy` 配合） |
| 契约 | ① 输入 `RenderItem` 列表 + `FrameContext` + `FrameParams`（提供 view/projection），输出可见子集或可见掩码；② 不得修改 `RenderItem`；③ 剔除结果通过 `SubmitContext::items` 交给 `SubmitPolicy`，两者解耦；④ **相机来源**：剔除发生在 pass 执行之前，使用 `Renderer::set_camera` 注册的默认相机（未注册时使用默认透视相机）；`PassBuilder::set_camera` 只影响该 pass 的 `FrameParams`，不改变剔除结果 |
| 组合约束 | `GpuCullPolicy` 需要 `BackendPolicy::supports_compute_passes()` |
| 与暂缓项 | `VisibilityPolicy` 暂缓 [ADR-011]；可见性统一由本策略承担 |

## 2.7 CommandPoolPolicy（命令缓冲分配策略）

| 项 | 内容 |
| --- | --- |
| 接口 | `loom::CommandPoolPolicy` |
| 内置实现 | **`PerFrameCommandPool`（默认，每帧一个 pool，帧末重置）**、`PerThreadCommandPool`、`PerPassCommandPool` |
| 契约 | ① 一个 pool 不得被多线程同时使用（含分配、录制、重置）；② 重置前必须确保 GPU 已消费完该帧命令；③ 不得跨帧持有命令缓冲 |

## 2.8 PresentPolicy（帧率控制策略）

| 项 | 内容 |
| --- | --- |
| 接口 | `loom::PresentPolicy` |
| 内置实现 | **`VSyncPresentPolicy`（默认）**、`MailboxPresentPolicy`、`FixedRatePresentPolicy`、`UnlimitedPresentPolicy` |
| 契约 | ① 只影响 `vkQueuePresentKHR` 的 present mode 选择；② 不得影响帧内命令录制；③ 设备不支持指定 mode 时按明确规则回退（优先 FIFO）并记录警告 |

------

## 2.9 Profile（预设组合）

| Profile | Sync | Lifetime | Submit | Backend | Allocator | Cull | CommandPool | Present |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| **Simple**（易用性优先） | Timeline | Auto | CpuSorted | DynamicRendering | VMA | Frustum | PerFrame | VSync |
| **Compatible**（旧设备优先） | FenceArray | Manual | Immediate | LegacyRenderPass | VMA | Frustum | PerFrame | VSync |
| **LargeScene**（规模优先） | Timeline | Auto | GpuDriven | DynamicRendering | VMA | Gpu | PerThread | Mailbox |
| **Expert**（全暴露） | 全部可选 | 全部可选 | 全部可选 | 全部可选 | 全部可选 | 全部可选 | 全部可选 | 全部可选 |

**默认 forward pass**：`Simple` / `Compatible` / `LargeScene` 注入一个默认 forward pass（`requires_depth` 只对它生效），并在内部调用 `PassBuilder::writeSwapchain()` [ADR-014]；`Expert` 不注入，使用者必须显式 `addPass` 并自己声明 swapchain 输出。这一列不是策略点，不改变 8 个策略的计数。

**Profile 语义**：

- `Simple`：开箱即用；设备不支持 timeline / dynamic rendering 时由具体策略内部回退，使用者代码不变。
- `Compatible`：面向 Vulkan 1.0/1.1 与旧驱动；不假设 compute / timeline。
- `LargeScene`：面向数万级可见物体；需要 compute 支持，否则 `Renderer::create` 返回 `InvalidPolicyCombination`。
- `Expert`：所有字段由使用者填充；未填字段在 `Renderer::create` 时被拒绝，不会静默使用默认值。

**当前实现状态**：`TimelineSyncPolicy` 已接入真实 Vulkan timeline semaphore，`FenceArraySyncPolicy` 已接入真实 VkFence 数组（均由 `Renderer` 初始化并用于帧回收）；`GpuDrivenSubmitPolicy` / `GpuCullPolicy` 在 compute 后端可用时走 compute 剔除与 `vkCmdDrawIndexedIndirect`，否则保留 CPU fallback；工厂签名不变（见 `07-LOOM-DATA-CONTRACTS.md` §9）。

------

## 2.10 策略构造约定

- 内置策略的**实现不进入公开头文件**；公开头文件只声明接口与 `create*Policy()` 工厂（ADR-020），工厂返回 `std::unique_ptr<Interface>`：

```cpp
auto profile = loom::Profile::Simple();
profile.present = loom::createUnlimitedPresentPolicy();
auto renderer = loom::Renderer::create(window, std::move(profile));
```

- 内置策略的具体类定义在 `src/policy/`，使用者不能按具体类型 `make_unique`；需要参数时由对应工厂重载接收。
- 自定义策略实现对应纯虚接口后用 `std::make_unique` 注入；不接受 `std::shared_ptr`，避免所有权歧义。
- 策略实例**不可跨 `Renderer` 复用**：`Profile` 的所有权转移给 `Renderer`。
- 每个策略接口必须提供 `const char* name() const noexcept`，用于日志、`exportJson()` 与兼容性错误信息；组合校验必须读取能力查询（`supportsExternalInjection()` / `isAutomatic()` / `requiresGpuDriven()` / `requiresGpuBackend()`），不得按 `name()` 字符串分支。

------

## 2.11 契约测试要求

每个策略实现（内置或自定义）必须通过 `test/contract/<policy>_contract.h`。契约条款数与测试项数由 CI 校验：

| 策略 | 契约测试文件 | 条款数 |
| --- | --- | --- |
| `SyncPolicy` | `test/contract/SyncPolicyContract.h` | 8 |
| `LifetimePolicy` | `test/contract/LifetimePolicyContract.h` | 7 |
| `SubmitPolicy` | `test/contract/SubmitPolicyContract.h` | 7 |
| `BackendPolicy` | `test/contract/BackendPolicyContract.h` | 3 |
| `AllocatorPolicy` | `test/contract/AllocatorPolicyContract.h` | 3 |
| `CullPolicy` | `test/contract/CullPolicyContract.h` | 4 |
| `CommandPoolPolicy` | `test/contract/CommandPoolPolicyContract.h` | 3 |
| `PresentPolicy` | `test/contract/PresentPolicyContract.h` | 3 |

**暂缓项**：`RecordingPolicy` / `VisibilityPolicy` 不进入当前选择点集合 [ADR-011]。新增前必须走 ADR，并先证明现有 8 个策略无法组合出所需行为。
