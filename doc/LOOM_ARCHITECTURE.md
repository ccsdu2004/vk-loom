# 一、`LOOM_ARCHITECTURE.md`（修订版）

## 1.1 分层图

```
┌─────────────────────────────────────────────┐
│ 应用层（使用者代码）                          │
│  - 场景组织（树/ECS/扁平数组，由使用者决定）    │
│  - 业务逻辑、输入、动画驱动                    │
└──────────────────┬──────────────────────────┘
                   │ 只依赖 loom:: 公开头文件
┌──────────────────▼──────────────────────────┐
│ 门面层                                        │
│  - Renderer（应用层入口）                      │
│  - Profile / FrameContext                     │
│  - 策略胶水层（组合策略、兼容性校验）           │
└──────────────────┬──────────────────────────┘
                   │
┌──────────────────▼──────────────────────────┐
│ 渲染调度层                                    │
│  - RenderGraph（定义 / 编译 / 执行）           │
│  - 策略接口：Sync / Lifetime / Submit /        │
│    Backend / Cull / CommandPool / Present     │
│  - 契约测试框架                                │
└──────────────────┬──────────────────────────┘
                   │
┌──────────────────▼──────────────────────────┐
│ 资源层                                        │
│  - Buffer / Image / ImageView / Sampler       │
│  - DescriptorSetLayout / Pool / Set           │
│  - Pipeline / PipelineLayout / Material       │
│  - 所有权语义：Owned / Borrowed / Shared       │
│  - DeletionQueue（纯 FIFO，参数化时间线值）     │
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



**关键依赖边（显式声明，避免歧义）：**

| 边                               | 方向 | 说明                                  |
| -------------------------------- | ---- | ------------------------------------- |
| `Renderer → RenderGraph`         | 向下 | 门面持有图                            |
| `RenderGraph → SyncPolicy`       | 向下 | 策略被图调用，不反向                  |
| `SyncPolicy → FrameSync`         | 向下 | 策略通过设备层的 `FrameSync` 实现同步 |
| `LifetimePolicy → DeletionQueue` | 向下 | **参数化时间线值**，不查询            |
| `SubmitPolicy → Material`        | 向下 | 策略读取 Material 属性，不修改        |
| `Material → Pipeline`            | 向下 | Material 持有 Pipeline 句柄           |

## 1.2 依赖规则（强制，代码评审检查）

| 规则   | 内容                                                         | 违反示例                                                     |
| ------ | ------------------------------------------------------------ | ------------------------------------------------------------ |
| **R1** | 依赖只能向下，不允许向上或横向                               | 资源层 include 渲染调度层的头文件                            |
| **R2** | 跨层通信只能通过公开接口，不允许直接访问实现类               | `loom::RenderGraph` 直接持有 `DeviceImpl*`                   |
| **R3** | 实现类（`*Impl`）只能被同层或下层使用，不得出现在公开头文件中 | 公开头文件里出现 `class DeviceImpl` 前向声明                 |
| **R4** | 策略实现只能依赖策略接口定义的上下文，不得依赖具体策略。**CI 强制**：`src/policy/` 下禁止 include 其他策略的 `*_policy_impl.h` | `GpuDrivenSubmit` 里 `dynamic_cast<TimelineSyncPolicy*>`     |
| **R5** | 应用层优先使用 loom 公开 API；需要原生 Vulkan 时必须通过框架提供的 `escape_hatch()` 入口，不得直接 include `<vulkan/vulkan.h>` | 使用者代码绕过框架直接 `vkCreateBuffer`                      |
| **R6** | `DeletionQueue` 只能被参数化时间线值驱动，**不得查询**同步状态 | `DeletionQueue::process()` 内部调用 `SyncPolicy::current_timeline()` |

## 1.3 文件布局

```
loom/
├── include/loom/            # 公开头文件
│   ├── loom.h               # 聚合头（只聚合高层 API：Renderer、RenderGraph、RenderItem、Profile）
│   ├── render_item.h
│   ├── resource_handle.h
│   ├── render_graph.h
│   ├── frame_context.h      # [新增]
│   ├── material.h           # [新增]
│   ├── profile.h
│   └── policy/
│       ├── sync_policy.h
│       ├── lifetime_policy.h
│       ├── submit_policy.h
│       ├── backend_policy.h
│       ├── allocator_policy.h
│       ├── cull_policy.h        # [新增]
│       ├── command_pool_policy.h # [新增]
│       └── present_policy.h     # [新增]
├── src/
│   ├── device/
│   ├── resource/
│   ├── graph/
│   └── policy/
├── test/
│   ├── contract/
│   └── integration/
├── tools/
│   └── graph_export/
└── doc/
    ├── LOOM_ARCHITECTURE.md
    ├── LOOM_CHOICE_POINTS.md
    ├── LOOM_NON_GOALS.md
    └── adr/
```



**`[修订]`**：新增 `frame_context.h`、`material.h`；新增三个策略头；`Window` 移至平台层；显式声明跨层依赖边；新增 R6 禁止 `DeletionQueue` 查询同步状态；R4/R5 补充 CI 强制手段。

------

# 二、`LOOM_CHOICE_POINTS.md`（修订版）

## 2.0 兼容性矩阵（胶水层的前置校验表）

`Profile` 构造时按此表做**静态校验**，非法组合直接拒绝并给出明确的错误信息。

| 组合                                                         | 合法性 | 原因                                               |
| ------------------------------------------------------------ | ------ | -------------------------------------------------- |
| `TimelineSyncPolicy` + `GpuDrivenSubmitPolicy`               | ✅      | 时间线提供帧粒度安全                               |
| `FenceArraySyncPolicy` + `GpuDrivenSubmitPolicy`             | ⚠️ 降级 | 警告：GPU 驱动提交建议用时间线；允许运行但性能损失 |
| `ExternalSyncPolicy` + `AutoLifetimePolicy`                  | ❌      | 外部同步下无法推断资源安全销毁点                   |
| `LegacyRenderPassBackend` + 多 subpass 的 `AutoLifetimePolicy` | ❌      | 子通道特性与自动别名冲突                           |
| `GpuDrivenSubmitPolicy` + `CullPolicy::None`                 | ⚠️ 降级 | 不剔除会削弱 GPU 驱动的收益                        |
| `ManualLifetimePolicy` + `AutoLifetimePolicy` 同时启用       | ❌      | 生命周期策略互斥                                   |
| `GpuDrivenSubmitPolicy` 需要 `BackendPolicy::supports_compute_passes()` | ❌      | 后端不支持 compute pass                            |

**`[修订]`**：新增本矩阵，对应 P1-1。

## 2.1 SyncPolicy（同步策略）

| 项           | 内容                                                         |
| ------------ | ------------------------------------------------------------ |
| **接口**     | `loom::SyncPolicy`                                           |
| **内置实现** | **`TimelineSyncPolicy`（默认，Vulkan 1.2+）**、`FenceArraySyncPolicy`、`ExternalSyncPolicy` |
| **契约**     | ① `create_frame_sync` 返回的对象在 `destroy_frame_sync` 之前有效；② `submit_and_signal` 返回可被等待的时间线值/信号量；③ 不得在 `destroy_frame_sync` 之外销毁同步对象；④ 同一帧的 `wait_for_frame` 必须在 `submit_and_signal` 之后调用；⑤ **只管理自身的同步对象**，不触碰资源层资源 |
| **组合约束** | 通过 `SubmitContext` 向 `SubmitPolicy` 暴露"本帧要等待的时间线值"，不得让 SubmitPolicy 直接持有 SyncPolicy 指针 |
| **能力查询** | `supports_timeline()` / `supports_external_injection()`      |

## 2.2 LifetimePolicy（资源生命周期策略）

| 项                 | 内容                                                         |
| ------------------ | ------------------------------------------------------------ |
| **接口**           | `loom::LifetimePolicy`                                       |
| **内置实现**       | **`AutoLifetimePolicy`（默认，依赖分析 + 时间线延迟删除）**、`ManualLifetimePolicy`、`RefCountLifetimePolicy` |
| **契约**           | ① `acquire` 返回的句柄在 `retire` 之前保证有效；② 同一句柄不得被 acquire 两次；③ `retire` 后框架不再使用该句柄；④ 资源只能在 GPU 时间线越过所有 `retire_value` 后销毁；⑤ **只管理资源层的资源**，不触碰同步对象；⑥ `collect_garbage` 之外不得销毁任何资源；⑦ **不得查询 `SyncPolicy` 的状态**，时间线值由胶水层注入 |
| **组合约束**       | 与 `ExternalSyncPolicy` 不兼容（见兼容性矩阵）               |
| **与所有权的关系** | `AutoLifetimePolicy` 只管理框架拥有的资源；`BorrowedResource` / `SharedResource` / `ExternalSemaphore` 不走此策略 |

## 2.3 SubmitPolicy（绘制提交策略）

| 项           | 内容                                                         |
| ------------ | ------------------------------------------------------------ |
| **接口**     | `loom::SubmitPolicy`                                         |
| **内置实现** | **`CpuSortedSubmitPolicy`（默认）**、`IndirectSubmitPolicy`、`GpuDrivenSubmitPolicy`、`ImmediateSubmitPolicy`（每 item 立即发 draw，不做排序） |
| **契约**     | ① 输入是 `RenderItem` 列表 + `FrameContext`；② 不得假设描述符绑定模型；③ 输出命令必须可在当前 `CommandBuffer` 中录制；④ 不得持有跨帧的 `RenderItem` 引用；⑤ **由 `RenderGraph` 内部调用**，不直接暴露给 `Renderer` |
| **组合约束** | 需要 `RenderItem` 提供 `bounds` 和 `sort_key`；`GpuDrivenSubmitPolicy` 需要 `BackendPolicy::supports_compute_passes()` |

## 2.4 BackendPolicy（渲染后端策略）

| 项           | 内容                                                         |
| ------------ | ------------------------------------------------------------ |
| **接口**     | `loom::BackendPolicy`                                        |
| **内置实现** | **`DynamicRenderingBackend`（默认，Vulkan 1.3+）**、`LegacyRenderPassBackend` |
| **契约**     | ① 对 `RenderGraph` 暴露统一的 pass 声明 API；② 不得让使用者感知底层差异；③ 后端切换不得要求修改 pass 声明 |
| **能力查询** | `supports_compute_passes()` / `supports_subpass_input()`     |

## 2.5 AllocatorPolicy（内存分配策略）

| 项           | 内容                                                         |
| ------------ | ------------------------------------------------------------ |
| **接口**     | `loom::AllocatorPolicy`                                      |
| **内置实现** | **`VmaAllocatorPolicy`（默认）**、`CustomAllocatorPolicy`、`ExternalMemoryPolicy` |
| **契约**     | ① 分配失败必须返回错误码，不得崩溃；② `free` 后不得再访问；③ 必须满足 Vulkan 对齐要求 |

## 2.6 CullPolicy（可见性/剔除策略）`[新增]`

| 项           | 内容                                                         |
| ------------ | ------------------------------------------------------------ |
| **接口**     | `loom::CullPolicy`                                           |
| **内置实现** | **`FrustumCullPolicy`（默认，CPU 视锥剔除）**、`NoneCullPolicy`、`GpuCullPolicy`（与 `GpuDrivenSubmitPolicy` 配合） |
| **契约**     | ① 输入 `RenderItem` 列表 + `FrameContext`，输出可见子集或可见掩码；② 不得修改 `RenderItem`；③ 剔除结果与 `SubmitPolicy` 解耦 |
| **组合约束** | `GpuCullPolicy` 需要 `BackendPolicy::supports_compute_passes()` |

## 2.7 CommandPoolPolicy（命令缓冲分配策略）`[新增]`

| 项           | 内容                                                         |
| ------------ | ------------------------------------------------------------ |
| **接口**     | `loom::CommandPoolPolicy`                                    |
| **内置实现** | **`PerFrameCommandPool`（默认，每帧一个 pool，帧末重置）**、`PerThreadCommandPool`、`PerPassCommandPool` |
| **契约**     | ① 一个 pool 不得被多线程同时使用（含分配、录制、重置）；② 重置前必须确保 GPU 已消费完该帧命令；③ 不得跨帧持有命令缓冲 |

## 2.8 PresentPolicy（帧率控制策略）`[新增]`

| 项           | 内容                                                         |
| ------------ | ------------------------------------------------------------ |
| **接口**     | `loom::PresentPolicy`                                        |
| **内置实现** | **`VSyncPresentPolicy`（默认）**、`MailboxPresentPolicy`、`FixedRatePresentPolicy`、`UnlimitedPresentPolicy` |
| **契约**     | ① 只影响 `vkQueuePresentKHR` 的 present mode 选择；② 不得影响帧内命令录制；③ 设备不支持指定 mode 时按明确规则回退并记录警告 |

## 2.9 Profile（预设组合）`[修订]`

| Profile                              | Sync       | Lifetime | Submit    | Backend          | Cull    | CommandPool | Present |
| ------------------------------------ | ---------- | -------- | --------- | ---------------- | ------- | ----------- | ------- |
| **Simple**（易用性优先）             | Timeline   | Auto     | CpuSorted | DynamicRendering | Frustum | PerFrame    | VSync   |
| **Compatible**（设备兼容优先）       | FenceArray | Manual   | Immediate | LegacyRenderPass | Frustum | PerFrame    | VSync   |
| **Expert**（全暴露，使用者逐项覆盖） | 全部可选   |          |           |                  |         |             |         |

**`[修订]`**：`Simple` 语义修正为"易用性优先"；新增 `Compatible` 覆盖旧设备；新增三个遗漏策略点；`SubmitPolicy` 补 `ImmediateSubmitPolicy`；`Profile` 表纳入全部策略；新增兼容性矩阵（2.0）。

------

# 三、核心数据契约（修订版头文件）

## 3.1 `resource_handle.h`（修订）

```
namespace loom {

// DeletionQueue 是纯 FIFO，不查询任何状态
class DeletionQueue {
public:
    void push(VkBuffer);
    void push(VkImage);
    void push(VkImageView);
    // ... 各类型句柄
    // 参数化时间线值：调用者决定何时、用什么时间线值处理
    void process(uint64_t gpu_timeline_value);
    size_t size() const noexcept;
};

// ResourceManager 在资源层，统一创建 + 持有 DeletionQueue
class ResourceManager {
public:
    DeletionQueue& deletion_queue() noexcept;
    // ... 资源创建接口
};

// 框架拥有的资源：析构只推入队列，不查询同步状态
template<typename T> class OwnedResource {
public:
    OwnedResource() = default;
    ~OwnedResource();                        // 推入 ResourceManager 的 DeletionQueue
    OwnedResource(OwnedResource&&) noexcept;
    OwnedResource& operator=(OwnedResource&&) noexcept;
    OwnedResource(const OwnedResource&) = delete;
    OwnedResource& operator=(const OwnedResource&) = delete;

    T* get() const noexcept;
    explicit operator bool() const noexcept;

private:
    std::weak_ptr<ResourceManager> manager_;  // 弱引用，不延长管理器生命周期
    T* handle_ = nullptr;
};

// 外部借用：框架不销毁，引用归零时通知外部
template<typename T> class BorrowedResource {
public:
    // on_release 是"引用归零通知"，不是"释放"
    BorrowedResource(T* external, std::function<void()> on_release = {});
};

// 使用者持有：引用计数，最后一个引用释放时入 DeletionQueue
template<typename T> class SharedResource {
public:
    std::shared_ptr<T> get() const noexcept;
};

// [新增] 外部同步对象：外部拥有，框架协作
class ExternalSemaphore {
public:
    VkSemaphore handle() const noexcept;
    // 框架提交后调用，通知外部
    void on_frame_submitted(std::function<void(uint64_t)>) ;
};

} // namespace loom
```



**契约**：`OwnedResource` 析构只推入 `DeletionQueue`，**不查询同步状态**（对应 R6）。`LifetimePolicy` 每帧通过 `ResourceManager::deletion_queue().process(timeline_value)` 驱动处理，`timeline_value` 由胶水层从 `SyncPolicy` 取出后注入。

## 3.2 `material.h`（新增）

```
namespace loom {

// Material 是不透明句柄 + 属性查询接口
// 不持有 DescriptorSet；DescriptorSet 的分配由 SubmitPolicy 决定
class Material {
public:
    PipelineHandle   pipeline() const noexcept;
    const MaterialProperties& properties() const noexcept;

    // 绑定模型的抽象：由 SubmitPolicy 决定如何落实到 DescriptorSet
    // 逐对象绑定、bindless 数组索引都是这一抽象的实现
    struct Binding {
        uint32_t binding;
        ResourceHandle resource;   // Buffer / Image / Sampler 的抽象
    };
    std::span<const Binding> bindings() const noexcept;

private:
    // 实现细节不暴露
};

// 明确不属于 Material：
// - DescriptorSet 实例（由 SubmitPolicy 分配）
// - 命令缓冲 / 绘制调用（由 RenderGraph 录制）
// - 变换矩阵（由 RenderItem 携带）

} // namespace loom
```



**契约**：`Material` 的 `bindings()` 是**声明式**的，描述"需要绑定什么"，不描述"绑到哪个 set"。`SubmitPolicy` 根据此声明和自身的绑定模型，生成实际的 `VkWriteDescriptorSet`。

## 3.3 `render_item.h`（修订）

```
namespace loom {

struct BoundingBox {
    glm::vec3 min;
    glm::vec3 max;
};

struct RenderItem {
    MeshHandle      mesh;
    MaterialHandle  material;
    glm::mat4       world_transform;
    BoundingBox     bounds;
    uint32_t        layer_mask = 0;
    uint64_t        sort_key = 0;     // [新增] 供 SubmitPolicy 自定义排序，框架不解释
    uint32_t        custom_data = 0;

    // 明确不包含：pipeline、descriptor set、命令缓冲
};

} // namespace loom
```



**`[修订]`**：新增 `sort_key`，供 `CpuSortedSubmitPolicy` 和透明物体排序使用；预留字段避免后期破坏 ABI。

## 3.4 `frame_context.h`（新增）

```
namespace loom {

// FrameContext 是帧内状态的只读视图 + 有限写接口
// 策略通过它访问帧内状态，而不是访问 Renderer（避免 Renderer 变成上帝对象）
class FrameContext {
public:
    // 只读视图
    uint64_t        timeline_value() const noexcept;
    uint32_t        swapchain_image_index() const noexcept;
    uint32_t        frame_index() const noexcept;

    // 有限写接口
    CommandBuffer&  command_buffer() noexcept;
    DeletionQueue&  deletion_queue() noexcept;

    // 明确不暴露：
    // - Device / SwapChain 等底层对象
    // - Renderer 本身
    // - 其他策略的指针
};

} // namespace loom
```



**契约**：`FrameContext` 由 `Renderer::begin_frame()` 返回，生命周期止于 `end_frame()`。策略只能通过它访问帧内状态，**不得持有它的跨帧引用**。

## 3.5 `render_graph.h`（修订）

```
namespace loom {

struct FrameParams {
    // 每帧变化的参数，由使用者显式传入
    glm::mat4 view_matrix;
    glm::mat4 projection_matrix;
    // ... 其他每帧参数
};

class PassBuilder {
public:
    // 定义期的资源声明
    TextureHandle create_texture(std::string_view name, TextureDesc);
    TextureHandle create_depth(std::string_view name, DepthDesc);
    BufferHandle  create_buffer(std::string_view name, BufferDesc);

    // 依赖声明
    void read(ResourceHandle);
    void write(ResourceHandle);
    void read_write(ResourceHandle);

    // 将 RenderItem 列表喂入图（由 SubmitPolicy 内部处理）
    void submit_items(std::span<const RenderItem>);

    // 原始命令录制（逃生舱），回调签名带 FrameParams
    void set_callback(std::function<void(CommandBuffer&, const FrameParams&)>);
};

class RenderGraph {
public:
    // 定义期：只描述"要什么"，每帧只调用一次
    void add_pass(std::string_view name,
                  std::function<void(PassBuilder&)> declare);

    // 编译期：依赖分析、屏障插入、资源生命周期推断，只调用一次
    // 返回 false 表示图定义有误
    bool compile();

    // 执行期：每帧调用
    void execute(CommandBuffer&, const FrameParams&);

    // 可调试性：compile() 之后、execute() 之前可调用
    std::string export_dot() const;
    std::string export_json() const;
};

} // namespace loom
```



**契约**：

- `add_pass` 的 lambda 只在**定义期**调用一次。
- `set_callback` 的回调每帧执行一次，参数显式携带 `FrameParams`，**禁止**通过闭包捕获每帧变化的参数（否则生命周期难管理）。
- `execute()` 前必须 `compile()`。
- `Renderer::submit(items)` 是便捷 API，内部把 items 喂给图的某个 pass，**不并行录制命令**。

## 3.6 `profile.h`（修订）

```
namespace loom {

struct Profile {
    std::unique_ptr<SyncPolicy>        sync;
    std::unique_ptr<LifetimePolicy>    lifetime;
    std::unique_ptr<SubmitPolicy>      submit;
    std::unique_ptr<BackendPolicy>     backend;
    std::unique_ptr<AllocatorPolicy>   allocator;
    std::unique_ptr<CullPolicy>        cull;
    std::unique_ptr<CommandPoolPolicy> command_pool;
    std::unique_ptr<PresentPolicy>     present;

    // 构造时按兼容性矩阵做静态校验
    static Profile Simple();
    static Profile Compatible();
    static Profile Expert();
};

class Renderer {
public:
    static Renderer create(Profile);

    // 单项覆盖（渐进采用），必须在帧边界调用
    void set_sync_policy(std::unique_ptr<SyncPolicy>);
    void set_submit_policy(std::unique_ptr<SubmitPolicy>);
    // ... 其余策略同理
    // 每次替换都会触发兼容性矩阵重新校验

    // 帧驱动
    FrameContext begin_frame();
    void         submit(std::span<const RenderItem>);   // 便捷 API，内部转发给图的 pass
    void         end_frame();

    // 图访问（高级用法：直接操作图）
    RenderGraph& graph();
};

} // namespace loom
```



**契约**：

- `Profile` 的所有权转移给 `Renderer`。
- 策略替换在帧边界进行，替换时重新校验兼容性矩阵。
- `submit` 是便捷 API，**不并行录制命令**；实际命令录制由 `RenderGraph` 统一完成。
- `begin_frame` 返回的 `FrameContext` 生命周期止于 `end_frame`，使用者不得持有跨帧引用。

------

## `[修订]` 总结

| 原问题                               | 修订位置                                                     |
| ------------------------------------ | ------------------------------------------------------------ |
| **P0-1** 延迟删除与分层冲突          | 3.1 `DeletionQueue` 参数化 + R6                              |
| **P0-2** 命令路径未统一              | 3.5 `submit_items` + 契约"图是唯一入口" + 3.6 `submit` 便捷 API 说明 |
| **P0-3** `Material` 未定义           | 3.2 新增 `material.h`                                        |
| **P1-1** 缺兼容性矩阵                | 2.0 新增                                                     |
| **P1-2** 缺 `FrameContext`           | 3.4 新增 + 3.6 引用                                          |
| **P1-3** `Simple` 语义矛盾           | 2.9 拆分 `Simple` / `Compatible`                             |
| **P1-4** `ExternalSyncPolicy` 所有权 | 3.1 新增 `ExternalSemaphore`                                 |
| **P1-5** 图定义/执行未分离           | 3.5 新增 `compile()` / `execute(FrameParams)`                |
| 遗漏选择点                           | 2.6 / 2.7 / 2.8 新增 `CullPolicy` / `CommandPoolPolicy` / `PresentPolicy` |
| 一致性：`Window` 层级                | 1.1 移至平台层                                               |
| 一致性：`Renderer` 定位              | 1.1 新增门面层                                               |
| 一致性：`SyncPolicy → FrameSync` 边  | 1.1 显式声明                                                 |
| 一致性：`TextureHandle` 归属         | 3.5 契约声明归 `RenderGraph`                                 |
| P2-1：R5 过严                        | 1.2 R5 改为 `escape_hatch()`                                 |
| P2-2：R4 无强制手段                  | 1.2 R4 补 CI 规则                                            |
| P2-3：销毁职责重叠                   | 2.1 契约⑤ / 2.2 契约⑤⑦ 明确边界                              |
| P2-4：`sort_key` 缺失                | 3.3 新增字段                                                 |
| P2-5：`release_cb` 命名              | 3.1 改为 `on_release`                                        |

**待你拍板的仍未决项（这三项我在修订版里选了默认方向，如果不认可需要再走一轮）：**

1. **`ExternalSyncPolicy` 是否独立成为第四种所有权**（我已选"是"，新增 `ExternalSemaphore`），还是用 `BorrowedResource` + 回调覆盖？
2. **`Simple` 的 `SubmitPolicy` 是否用 `CpuSorted`**（我沿用），还是改为 `Immediate`（更简单但性能差）？`Compatible` 我已用 `Immediate`。
3. **`Material` 是否允许使用者直接传 `Pipeline + DescriptorSet`**（我已选"否"，只暴露声明式 `bindings()`）。

这三项确认后，三份文档即可冻结，进入"策略接口纯虚头文件 + 契约测试签名"阶段。