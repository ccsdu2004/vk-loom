# 18. Loom 设计评审：框架哲学、OO 六原则与设计模式

> 评审基线：2026-11-29，commit `9aea0e2`。
> 范围：`loom` 核心、公开策略、`RenderGraph` / `PassBuilder`、辅助库边界、样例与工程流程。
> 性质：评审记录，不是公开契约；公开契约仍以 [07-LOOM-DATA-CONTRACTS.md](07-LOOM-DATA-CONTRACTS.md) 和 [10-LOOM-LIBRARY-STRUCTURE.md](10-LOOM-LIBRARY-STRUCTURE.md) 为准。
> 关联记录：[12-LOOM-INTERFACE-REVIEW.md](12-LOOM-INTERFACE-REVIEW.md) 偏接口与实现，[15-LOOM-SRP-AUDIT.md](15-LOOM-SRP-AUDIT.md) 偏职责拆分；本文从框架哲学、OO 六原则和设计模式做整体评审，并更新近期 MSAA、pass 辅助函数和性能改动后的状态。

## 1. 评审范围与方法

### 1.1 范围

| 范围 | 主要对象 | 关注点 |
| --- | --- | --- |
| 框架哲学 | [01-LOOM-PHILOSOPHY.md](01-LOOM-PHILOSOPHY.md)、[02-LOOM-NON-GOALS.md](02-LOOM-NON-GOALS.md)、[16-LOOM-POSITIONING.md](16-LOOM-POSITIONING.md) | 五个信念是否被代码兑现 |
| 核心门面 | `Renderer`、`RenderGraph`、`PassBuilder` | 变化原因、职责、可扩展性 |
| 策略体系 | `policy/*.h`、`Profile`、`create*Policy()` | 可替换性、能力查询、契约一致性 |
| 资源与所有权 | `ResourceHandle`、`OwnedResource`、`ResourceView`、`LifetimePolicy` | 生命周期、封装、RAII |
| 命令与后端 | `CommandBuffer`、`RenderGraphBackend`、Vulkan 后端 | 接口隔离、LSP、可扩展性 |
| 辅助库与样例 | `loom_ext/*`、`samples/common/*` | 边界、复用、组合 |
| 工程流程 | 文档、测试、ABI、CI | 可交付性与可验证性 |

### 1.2 判定标准

本文使用三组标准：

1. **框架哲学五信念**：场景是数据、渲染是工作；给选择不给决定；默认值有主见且保留逃生舱；契约先于实现；可调试性是架构的一部分。
2. **OO 六原则**：单一职责（SRP）、开闭（OCP）、里氏替换（LSP）、接口隔离（ISP）、依赖倒置（DIP）、迪米特法则（LoD）。合成复用（CRP）作为补充原则单独评审。
3. **设计模式**：Strategy、Factory、Builder、Facade、Pimpl、Adapter、Composite、Command、Observer、Object Pool、Null Object、RAII/Ownership。

### 1.3 评分说明

| 评分 | 含义 |
| --- | --- |
| A | 方向正确，契约清晰，新增能力的成本可控 |
| B | 方向正确，但存在局部耦合或文档缺口 |
| C | 多个变化原因或语义不一致，后续功能会继续堆积 |
| D | 已成为后续开发的阻塞点，应优先处理 |

## 2. 总体结论

### 2.1 评分总表

| 维度 | 评分 | 结论 |
| --- | --- | --- |
| 框架哲学一致性 | A- | 五个信念总体被兑现；主要缺口在能力回退的可解释性 |
| 单一职责 | B | 模块边界好；`Renderer` 和几个 Vulkan 大文件仍偏重 |
| 开闭原则 | B | 策略是强扩展点；Vulkan 专用策略仍靠高层 `dynamic_cast` 发现 |
| 里氏替换 | B- | 大多策略契约清晰；可选命令接口和回退策略存在语义差异 |
| 接口隔离 | B | 命令子接口做得好；`CommandBuffer` 基接口和 `MaterialDesc` 仍偏宽 |
| 依赖倒置 | B | 高层依赖策略抽象；但高层仍知道 Vulkan 专用策略服务 |
| 迪米特法则 | B- | 公开门面克制；内部存在多层 `get()->` 与 `context->` 穿透 |
| 合成复用 | A- | 策略、图、样例 pass 辅助函数都以组合为主 |
| 设计模式使用 | A- | Strategy/Builder/Pimpl/Composite 使用成熟；Null Object 需收敛 |

### 2.2 三个最值得保持的设计

1. **策略 + Profile 的组合根**：8 个策略点由 `Profile` 组合，默认 Profile 有主见，`Expert()` 留出完全自定义入口。这是“给选择不给决定”的核心落点。
2. **所有权类型 + pimpl + Expected**：`OwnedResource` / `ResourceView` / `BorrowedResource` / `SharedResource` 把所有权放进类型系统；长期门面使用 pimpl，错误路径统一返回 `Expected`。
3. **RenderGraph 的声明式契约与可调试性**：pass 依赖、屏障、资源生命周期、`exportDot` / `exportJson`、pass timing 和验证层共同构成可验证的渲染调度。

### 2.3 三个最需要关注的风险

1. **`Renderer` 仍是事实上 God Facade**：设备、资源、策略、帧循环、诊断、默认相机、默认 pass 都在一个公开类上。它作为门面合理，但内部实现不应继续膨胀。2026-11-29 已把帧生命周期抽到 `detail::FrameDriver`，`RendererImpl` 收缩为资源/策略/门面状态；公开门面仍聚合较多入口。
2. **Vulkan 专用策略靠 `dynamic_cast` 发现**：`asVulkanSyncPolicy`、`asVulkanCommandPoolPolicy`、`asVulkanAllocatorBinding`、`asGpuCullBackendBinding` 让高层知道具体策略能力；新增带后端钩子的策略仍要改 `Renderer`。
3. **可选命令接口与静默空实现**：`CommandBuffer` 的 compute/indirect/query/secondary 访问器返回 `nullptr`，`bindMaterial(material, layout)` 默认回退到无 layout 版本。调用方难以区分“不支持”和“支持但没做”。

## 3. 框架哲学对照

### 3.1 场景是数据，渲染是工作

**评价：A。** 核心只消费扁平 `RenderItem`，场景层级、动画、世界坐标转换留在 `loom-scene`、`loom-animation`、`loom-world` 等辅助库；渲染正确性不依赖场景结构。`SceneGallery` 和样例 pass 辅助函数进一步证明“场景数据”和“pass 组合”可以分开。

**缺口：** `loom-world` 仍是实验性，超大场景/分页/LOD 尚未形成发布契约；这与 [16-LOOM-POSITIONING.md](16-LOOM-POSITIONING.md) 的定位一致，但需要在发布说明中持续强调。

### 3.2 给选择，不给决定

**评价：A-。** `Profile` 提供 `Simple` / `Compatible` / `LargeScene` / `Expert` 四条路径；每个策略都有接口和工厂；`Renderer::set*Policy` 支持运行期替换（帧中禁止）。这是框架最有辨识度的设计。

**缺口：**

- `BackendPolicy` 在设备创建后不能切换 dynamic/legacy 路径，这是合理的，但接口语义看起来像可随时替换；需要在契约中更醒目地声明“设备绑定后不可变”。
- 策略回退（VMA 不可用、GPU cull 不可用、GPU-driven 不可用）会打印警告，但 `Renderer` 没有统一的“当前实际策略/能力”查询入口；使用者只能通过 `capabilities()` 间接推断。建议提供只读的 `activePolicySummary()` 或诊断输出。

### 3.3 默认值有主见，逃生舱存在

**评价：B+。** 默认 Profile 可直接跑；`EscapeHatch` 统一暴露原生命令缓冲/设备；`RenderGraph` 允许 pass 内录制原始命令。默认值不是空参数堆。

**缺口：**

- `createVmaAllocatorPolicy()` 在 VMA 不可用时返回一个名为 `"VmaAllocatorPolicy"` 的 `HeapAllocatorPolicy`，但 `supportsGpuAllocation()` 为 `false`。名字与能力不一致，容易让调用方误判。
- 可选命令接口返回 `nullptr` 是合理的逃生舱，但基类同时提供了默认空实现，削弱了“显式失败”的契约。

### 3.4 契约先于实现

**评价：A-。** `Expected` 错误模型、`doc/07` 数据契约、ADR、契约测试、golden 测试、ABI 测试和 install check 形成了可执行的契约体系。`RenderGraph::compile()` 用 `bool` + 日志作为定义期异常是明确记录过的例外。

**缺口：**

- 部分可选能力没有“不可用”错误，而是静默 no-op；这与“契约先于实现”冲突。
- 文档编码不一致：`TODO.md` 为 GBK 且含损坏字节，`doc/12`、`doc/15` 也有历史乱码；虽然不影响契约测试，但会降低可读性和工具一致性。建议统一为 UTF-8，并把 mojibake 检查加入文档检查。

### 3.5 可调试性是架构的一部分

**评价：A-。** `exportDot` / `exportJson`、pass timing、debug marker、GPU 时间戳、验证层、ABI/install 检查都是架构的一部分，而不是事后补丁。近期的 pass enable、MSAA resolve 和 pass 辅助函数也没有破坏这些诊断入口。

**缺口：** 缺少自动化的启动耗时/帧提交性能回归；`RenderGraph` 导出的可读性可以进一步改善（例如把 disabled pass、resolve 关系显式展示）。这些属于 P2。

## 4. 面向对象六原则评审

### 4.1 单一职责（SRP）

**评分：B。**

做得好的部分：

- 模块级边界清晰：核心只提供渲染机制，文本/几何/导入/输入/动画/场景/特效/UI/世界分别在独立库。
- 策略按关注点拆分：Sync、Lifetime、Submit、Backend、Allocator、Cull、CommandPool、Present 各自独立。
- 内部大文件已经过多轮拆分：`Renderer` 拆为 lifecycle/resources/frame/diagnostics，`VulkanContext` 拆为 device/buffers/images/swapchain，`VulkanGraphBackend` 拆为 helpers/resources/passes。

仍需关注：

- `Renderer` 仍是 God Facade：资源创建、帧循环、策略切换、默认相机、默认 forward pass、GPU 计时、测试钩子都在一个公开类上。作为门面可接受，但内部实现应继续委托给 `FrameDriver`、`ResourceFacade`、`PolicySet` 等单元。
- 2026-11-29 已抽取 `detail::FrameDriver`：`RendererImpl` 从约 900 行降到约 200 行，帧槽位、sync、command pool、culling、item transform、pass timing 和 submit 移入 `FrameDriver`。`FrameDriver.cpp` 约 650 行，仍可继续拆分为帧执行、提交和计时单元。
- `VulkanGraphBackendPasses.cpp` 接近 1000 行，混合 dynamic/legacy render pass、subpass、resolve、swapchain 转换和 present 准备；新增附件能力会继续改同一个大函数。
- `VulkanContextSwapchain.cpp`、`VulkanCommandBufferBindings.cpp` 也偏大，分别混合交换链/提交/恢复和描述符解析/写入/绑定。

建议：保持公开门面稳定，优先把内部“帧驱动”和“pass 录制”拆成可命名的单元；不要为了行数拆分无独立语义的代码。

### 4.2 开闭原则（OCP）

**评分：B。**

做得好的部分：

- 新增策略不需要修改 `Renderer::create` 的主流程；`Profile` 是组合根。
- `RenderGraphBackend` 是虚接口，dynamic/legacy 路径可替换。
- 新的 effect/pass 可以在样例或 `loom-effex` 中组合，不必改核心；近期的 `samples/common/Passes.h` 就是这种扩展。
- 导入器按格式分发，新增格式不需要改渲染核心。

风险：

- 高层通过 `detail::asVulkan*` 和 `dynamic_cast` 发现具体策略能力；新增一个需要设备钩子的策略（例如新的同步/分配/命令池策略）仍要修改 `Renderer`。这把“策略可替换”限制在已知的 Vulkan 专用接口上。
- 新增资源类型或 pass 附件能力仍需要改 `TextureDesc` / `RenderGraph` / `RenderGraphBackend` / Vulkan 后端；这是框架级能力扩展，不能完全避免，但应通过小而清晰的扩展接口承载。
- `CommandBuffer` 的新能力目前通过新增访问器实现；方向正确，但基接口会持续变宽。

建议：引入一个显式的 `PolicyServices` 或“能力注册”边界，让策略把可选服务交给 `Renderer`，而不是让 `Renderer` 逐个 `dynamic_cast`。如果暂时不做，应在文档中把它标记为“已知的 Vulkan 专用扩展例外”，避免继续扩散。

### 4.3 里氏替换（LSP）

**评分：B-。**

做得好的部分：

- 策略契约在 `doc/06` 中写得较完整，失败路径多用 `Expected`。
- `ExternalSyncPolicy` 的 `waitForFrame` 是 no-op，但 `supportsExternalInjection()` 明确暴露了差异，调用方可以分支。
- `GpuDrivenSubmitPolicy` / `GpuCullPolicy` 有 CPU fallback，且组合校验会拒绝明确不支持的组合。

风险：

- 可选命令接口的默认 `nullptr`/空实现让“支持”与“不支持”不可区分；这同时是 ISP 和 LSP 问题。
- `createVmaAllocatorPolicy()` 的 fallback 名字与能力不一致，违反“实现应兑现接口承诺”的直觉。
- `BackendPolicy` 的 dynamic/legacy 切换在设备创建后不可变，但接口本身没有表达这一前置条件；`setBackendPolicy` 的拒绝是运行时补丁，而不是类型/契约层面的约束。
- `LifetimePolicy` 的 `acquire` / `retire` 现在通过 `ResourceHandle` / `ResourceManager` 使用，方向正确；但 `Renderer` 只直接调用 `collectGarbage`，读者容易误以为另外两个方法是死接口。建议在文档中明确调用路径。

建议：用能力查询对象或 `std::optional` / `Expected` 表达“不支持”；把回退策略命名为真实能力；对不可变策略使用“创建时固定”的构造契约，而不是运行期拒绝。

### 4.4 接口隔离（ISP）

**评分：B。**

做得好的部分：

- `ComputeCommands`、`IndirectDrawCommands`、`QueryCommands`、`SecondaryCommands` 把可选能力从 `CommandBuffer` 中拆出。
- 策略接口按关注点拆分，没有把所有能力塞进一个 `RenderPolicy`。
- pimpl 隐藏了大部分实现细节；`EscapeHatch` 是唯一的原生逃生口。

风险：

- `CommandBuffer` 基接口仍包含绑定、绘制、viewport/scissor、debug、escape 等较多方法；对只需要绘制的消费者偏宽。
- `MaterialDesc` / `Material::Binding` 是宽聚合体，容易出现非法组合；虽然 `MaterialValidation` 会校验，但类型层面没有分组。
- `include/loom/internal/*` 已迁入 `src/private/loom/internal`，只对内部 target 和契约测试可见，不再安装到公开 include。
- `Profile` 聚合 8 个 `unique_ptr`，是组合根而不是服务定位器；这是合理的宽接口，但 `Expert()` 要求调用方填满所有槽位，使用门槛较高。

建议：内部头可见性已收敛；`CommandBuffer` 是否继续拆分为“图形状态/调试”子接口，应基于真实消费者需求，而不是形式上的 ISP。

### 4.5 依赖倒置（DIP）

**评分：B。**

做得好的部分：

- 核心依赖策略抽象，而不是具体策略；`Profile` 注入实现。
- 平台层通过 `Window` 适配 GLFW；渲染后端通过 `RenderGraphBackend` 适配 Vulkan；导入器依赖核心数据契约。
- `loom` 核心不依赖文本/几何/场景等辅助库，方向正确。

风险：

- `Renderer` 依赖 Vulkan 专用策略服务（`VulkanSyncPolicy`、`VulkanCommandPoolPolicy`、`VulkanAllocatorBinding`、`GpuCullBackendBinding`），并通过 `dynamic_cast` 获取；高层仍然知道“具体后端能力”。
- 核心本身就是 Vulkan 框架，`RendererImpl` 直接包含 Vulkan 类型是设计选择，不是缺陷；但“策略层”可以更干净地隔离这些能力。
- `CommandBuffer` 的 `EscapeHatch` 把原生 Vulkan 句柄暴露给使用者；这是有意的逃生舱，但需要明确的契约边界。

建议：在策略层引入显式的可选服务接口或 `PolicyCapabilities` 查询；把 Vulkan 专用初始化从 `Renderer` 移到策略自身的 `attach()` 阶段（如果策略需要宿主服务，则通过一个小的 `PolicyHost` 接口注入）。

### 4.6 迪米特法则（LoD）

**评分：B-。**

做得好的部分：

- 公开 API 以 `Renderer`、`RenderGraph`、`MaterialHandle`、`MeshHandle` 等门面为主，使用者不需要了解 Vulkan 细节。
- `FrameContext`、`SubmitContext` 限制了 pass/submit 策略可访问的数据。
- `EscapeHatch` 是唯一的有意穿透点。

风险：

- 内部存在大量 `material.get()->...`、`mesh.get()->...`、`context->...`、`impl_->...` 多级穿透；对框架内部可以接受，但会让内部单元之间形成隐式耦合。
- `SubmitPolicy` 直接读取 `Material`/`Mesh` 的具体接口，而不是更窄的“绘制所需视图”；这提高了策略实现的耦合度。
- `PassExecutor` 直接访问 `RenderGraph::Impl` 的 pass/资源/barrier 细节；这是内部实现，但边界应保持在一个 friend/内部 API 单元内。

建议：内部可以保留 friend/内部访问器，但应为高频路径提供窄视图（例如 `MeshDrawView`、`MaterialBindingView`）；公开 API 继续保持严格门面。

### 4.7 合成复用（CRP，补充）

**评分：A-。**

做得好的部分：

- 策略、Profile、RenderGraph、样例 pass 辅助函数都以组合为主。
- 没有引入 pass 基类或全局 PassFactory；`samples/common/Passes.h` 用自由函数 + 描述符组合常见模式，符合“组合优于继承”。
- `FullscreenEffect`、`SceneGallery`、`ParticleEffect` 都是组合式复用。

风险：

- `VmaAllocatorPolicy` 继承 `HeapAllocatorPolicy` 以复用 fallback；这是实现继承，不是配置继承。可考虑改为持有 `HeapAllocatorPolicy` 成员，避免脆弱基类。
- `VulkanCommandBuffer` 多接口继承是接口实现，不是实现复用，合理。

建议：保留组合式扩展点；避免把“通用 pass 基类”引入核心。

### 4.8 原则评分表

| 原则 | 评分 | 关键证据 | 主要风险 |
| --- | --- | --- | --- |
| SRP | B | 模块/策略拆分好；`Renderer` 门面偏重 | `RendererImpl`、Vulkan pass 大文件 |
| OCP | B | 策略、后端、导入器可扩展 | Vulkan 专用策略 `dynamic_cast` |
| LSP | B- | 契约文档完整；回退有警告 | 可选命令 no-op、VMA fallback 命名 |
| ISP | B | 命令子接口、策略拆分 | `CommandBuffer` 基接口、内部头暴露 |
| DIP | B | 高层依赖策略抽象 | 高层知道 Vulkan 专用策略服务 |
| LoD | B- | 公开门面克制 | 内部多级穿透、宽 `Material`/`Mesh` 访问 |
| CRP | A- | 策略/图/样例组合 | `VmaAllocatorPolicy` 继承复用 |

## 5. 设计模式使用评审

### 5.1 使用良好的模式

| 模式 | 落点 | 评价 |
| --- | --- | --- |
| Strategy | 8 个策略点 + `Profile` | 框架核心优势；接口清晰，默认实现可用 |
| Factory | `Renderer::create`、`create*Policy`、`ResourceFactory` | 隐藏构造细节；但工厂数量较多，回退工厂命名需修正 |
| Builder | `PassBuilder`、`ParticleBuilder`、`MeshDataBuilder` | 声明式构建，适合定义期；没有引入第二套 pass builder |
| Facade | `Renderer`、`EscapeHatch` | 降低使用门槛；`Renderer` 需控制内部膨胀 |
| Pimpl | `Renderer`、`Material`、`Window`、资源类 | ABI 边界清晰，公开头稳定 |
| Adapter | `WindowGlfw`、`VulkanGraphBackend`、导入器 | 平台/格式/后端适配方向正确 |
| Composite | `RenderGraph`、UI 控件树 | 树/图组合自然，没有把场景图塞进核心 |
| Command | `CommandBuffer`、`RecordedCommands` | 录制与执行分离；可选能力用子接口表达 |
| Object Pool | descriptor pool、command pool、pipeline cache、async job | 复用成熟，减少分配 |
| RAII/Ownership | `OwnedResource`、`ResourceView`、`BorrowedResource`、`SharedResource` | 所有权在类型上可见，是项目最强的基础设计之一 |

### 5.2 使用过度或不足的模式

| 模式 | 现状 | 评审 |
| --- | --- | --- |
| Observer / Callback | pass callback、pass timing、async submitter 使用 `std::function` | 合理；但应避免在每帧热路径重复创建/赋值，近期已减少部分分配 |
| Null Object | 可选命令接口返回 `nullptr`；VMA fallback 名为 VMA | 过度使用；应改为能力查询/`Expected`，避免静默 no-op |
| Singleton | 未使用 | 正确；没有全局渲染上下文 |
| Registry / 通用 PassFactory | 未引入 | 正确；当前样例用自由函数/描述符组合即可 |
| Template Method | 未大量使用 | 正确；策略比模板方法更适合当前选择点 |

### 5.3 模式与反模式对照

| 现象 | 对应模式/反模式 | 判断 |
| --- | --- | --- |
| `Renderer` 同时做资源、帧、策略、诊断 | God Facade | 可接受的门面，但内部应拆分 |
| `dynamic_cast` 发现 Vulkan 策略能力 | 能力下转型 | 局部合理，需收敛为显式服务接口 |
| 可选命令接口默认 `nullptr`/空实现 | Null Object 滥用 | 应显式表达不支持 |
| `Profile` 聚合 8 个策略 | 组合根 | 合理，不是 Service Locator |
| ~~公开 `include/loom/internal/*`~~ | 已收敛 | 已迁入 `src/private/loom/internal` |
| 样例手写大量 pass lambda | 缺少复用 | 已用 `samples/common/Passes.h` 缓解，继续迁移重样例 |

## 6. 架构热点与风险

### 6.1 `Renderer` God Facade

`Renderer` 同时承担资源创建、帧循环、策略切换、默认相机、默认 forward pass、GPU 计时、pipeline cache、测试钩子。作为公开门面，这种集中降低了学习成本；作为实现类，它让新增能力容易继续堆在同一个类上。

**已处理（2026-11-29）：** 帧生命周期已抽到 `detail::FrameDriver`，`RendererImpl` 从约 900 行降到约 200 行；`Renderer` 的 `beginFrame`/`endFrame`/`draw`/`submit` 现在只做转发。

**后续建议：** 保持公开 API，下一步拆 `ResourceFacade`、`PolicySet`、`Diagnostics`，并把 `FrameDriver.cpp` 内部再拆为帧执行、提交、计时单元。

### 6.2 大文件与职责集中

当前最值得继续拆分的文件：

| 文件 | 风险 | 建议 |
| --- | --- | --- |
| `FrameDriver.cpp` | 帧槽位、sync、command pool、剔除、变换、timing、提交 | 继续拆 `FrameExecutor` / `SubmitCoordinator` / `PassTiming` |
| `VulkanGraphBackendPasses.cpp` | dynamic/legacy/subpass/resolve/present 混合 | 拆 `BeginPass`、`MultiPass`、`Resolve`、`Present` |
| `VulkanContextSwapchain.cpp` | 交换链、acquire/present、提交、恢复混合 | 拆 `Swapchain`、`FrameSubmit`、`Recovery` |
| `VulkanCommandBufferBindings.cpp` | 描述符解析、写入、push descriptor、uniform 混合 | 拆 `DescriptorResolver`、`DescriptorWriter`、`Binding` |

### 6.3 策略能力的动态发现

`Renderer` 通过 `asVulkanSyncPolicy`、`asVulkanCommandPoolPolicy`、`asVulkanAllocatorBinding`、`asGpuCullBackendBinding` 发现策略能力。这让策略层与 Vulkan 后端强耦合，也让新增策略必须修改高层。

**建议：** 定义窄的可选服务接口（`PolicyHost` / `PolicyServices`），由策略在初始化时注册；`Renderer` 只依赖注册表或能力查询，不做具体类型分支。若短期不做，至少在文档中标注为“Vulkan 专用策略例外”，并禁止继续扩散。

### 6.4 可选命令接口与静默空实现

`CommandBuffer` 的 compute/indirect/query/secondary 访问器返回 `nullptr`，`bindMaterial(material, layout)` 默认回退到无 layout 版本。调用方必须知道“nullptr 表示不支持”，而默认回退又让错误更隐蔽。

**建议：** 保留子接口，但把可选能力表达为 `Expected`/`std::optional` 或显式 `Capability` 查询；移除“默认空实现”对契约的模糊化，或者在文档中明确“不支持时不得调用”。

### 6.5 资源生命周期与所有权

`OwnedResource` / `ResourceView` / `BorrowedResource` / `SharedResource` 是强设计；`LifetimePolicy` 的 `acquire`/`retire` 通过 `ResourceHandle` / `ResourceManager` 使用，`Renderer` 只直接调用 `collectGarbage`。这比旧评审记录中的“策略方法未被使用”更健康。

风险仍在：`ResourceView` 可以绑定到临时所有者；如果 `Renderer` 比资源所有者活得久，存在静默泄漏/悬空风险。建议在文档和测试中补充“视图不得跨所有者生命周期”的负面用例。

### 6.6 线程与热路径

- 每材质 `bind_mutex`、全局 pipeline cache mutex 仍是潜在的争用点；多线程命令录制尚未成为正式契约。
- 近期已缓存 RenderGraph 结构、复用屏障 scratch、减少 per-draw 分配和每帧临时对象；方向正确。
- 仍需补充：提交策略排序键、绑定去重、`uploadUniforms` 索引缓存、同步等待超时。

### 6.7 文档、CI 与可交付性

- 文档体系完整，但存在编码不一致：`TODO.md` 为 GBK 且含损坏字节，`doc/12`、`doc/15` 有历史乱码；建议统一 UTF-8，并在文档检查中加入 mojibake/替换字符检测。
- GitHub Actions 已固定 `windows-2022` 并解决 fonts 子模块公开访问问题；仍建议增加 SDK/编译器缓存、ABI/benchmark 回归任务。
- `samples/common/Passes.h` 已开始收敛样例 pass 样板；下一步迁移 `postfx_gallery`、`shadow_demo` 等重样例，再评估是否上移到 `loom-effex`。

### 6.8 ABI 与公开契约

- pimpl 和显式导出宏让 ABI 边界可控；`abi_exports` 与 `abi_contract_layout` 提供了可执行的基线。
- 近期 `TextureDesc` / `DepthDesc` 增加 `sample_count`、`DeviceCapabilities` 增加 `max_sample_count`，属于公开值类型/能力结构变更；pre-1.0 可接受，但应同步 ABI 基线和 ADR/CHANGELOG。
- 需要明确区分“公开稳定面”和“内部/实验面”：`loom-ui`、`loom-world`、`include/loom/internal/*` 应继续标注为非稳定或非公开。

## 7. 改进建议与优先级

### 7.1 P0：影响扩展与正确性

1. [x] 拆分 `RendererImpl` 的帧驱动职责：`FrameDriver` 已抽取；后续继续拆 `FrameDriver` 内部的提交与计时职责。
2. [x] 收敛 Vulkan 专用策略发现：引入 `PolicyServiceAware` / `PolicyServices`，`Renderer` 只做一次通用能力下转型，不再识别具体 Vulkan 策略类型。
3. [x] 修正 `createVmaAllocatorPolicy()` 的 fallback：不可用时返回 `UnavailableVmaAllocatorPolicy`，并通过 `AllocatorPolicy::isAvailable()` 显式报告。
4. [x] 对可选命令接口建立能力查询：`CommandBuffer::capabilities()` + `CommandCapability`，layout-aware `bindMaterial` 改为纯虚，不再提供静默回退。
5. [x] 拆分 `VulkanGraphBackendPasses.cpp`：multi-pass、transition、swapchain 逻辑已移到独立编译单元。

### 7.2 P1：维护成本与一致性

1. [x] 拆分 `VulkanContextSwapchain.cpp` 和 `VulkanCommandBufferBindings.cpp`。
2. [x] 将 `include/loom/internal/*` 迁入 `src/private`，并明确为非公开实现头。
3. [ ] 为 `MaterialDesc` 的互斥能力分组（depth/stencil/blend/descriptor）提供更清晰的校验或子结构。
4. [x] 统一文档编码为 UTF-8，清理 mojibake 残留。
5. [x] 补充 `ResourceView` 生命周期负面测试；`BorrowedResource` 构造改为 `explicit`，禁止裸指针隐式生成 view。
6. [x] 将 `samples/common/Passes.h` 推广到 `postfx_gallery` / `shadow_demo`；`FullscreenPasses.h` 拆分，稳定后评估上移 `loom-effex`。

### 7.3 P2：体验与性能

1. `CommandBuffer` 基接口按真实消费者继续拆分（图形状态/调试）。
2. 提交策略排序键、绑定去重、uniform 索引缓存、同步等待超时。
3. CI 缓存 SDK/编译器；增加启动耗时和 benchmark 回归。
4. `RenderGraph` 导出中显式显示 disabled pass、resolve 关系和实际策略。
5. 为 `VmaAllocatorPolicy` 用组合替代 `HeapAllocatorPolicy` 继承。

### 7.4 建议的落地顺序

1. 先做 P0 中的“策略能力边界”和“可选接口显式化”，因为它们决定后续扩展成本。
2. 再做内部大文件拆分，保持公开 API 不变。
3. 最后处理样例迁移、文档编码和 CI/benchmark。

## 8. 结论

Loom 的整体架构是**方向正确且哲学一致**的：策略 + Profile 提供了明确的选择点，所有权类型和 pimpl 提供了可靠的资源/ABI 边界，RenderGraph 和契约测试提供了可验证的渲染调度。它没有落入“全包式场景图”或“裸封装”的两种常见陷阱。

当前主要债务不是抽象错误，而是**内部职责集中**和**可选能力的建模方式**：`Renderer` 门面偏重、Vulkan 专用策略靠 `dynamic_cast`、可选命令接口存在静默 no-op。这些问题会随着 MSAA、pass 辅助函数、更多后端能力继续放大，因此建议按 P0/P1 分阶段收敛。

同时应避免引入通用 `PassFactory` 或 pass 基类来“解决”样例重复；近期的 `samples/common/Passes.h` 已经证明，组合式描述符 + 自由函数更符合框架的“显式、组合、可验证”哲学。

## 9. 后续更新

### 9.1 FrameDriver 抽取（2026-11-29）

- `RendererImpl.h` 从约 900 行降到约 200 行；帧生命周期移入 `detail::FrameDriver`（`src/private/loom/internal/FrameDriver.h`、`src/device/FrameDriver.cpp`）。
- `Renderer` 的 `beginFrame` / `endFrame` 委托给 `FrameDriver`；`draw` / `submit` 通过 `addItem` / `addItems` 喂入帧驱动；策略切换使用 `destroyFrameSyncs` / `releaseCommandPools`。
- 验证：Debug `-L cpu` 439/439；Debug/Release `-L samples` 81/81；Release `-L policy` 13/13。
- 已收敛：`FrameDriver`、`VulkanContextSwapchain.cpp` / `VulkanCommandBufferBindings.cpp`、样例 pass helpers；`include/loom/internal/*` 已迁入 `src/private/loom/internal`。

### 9.2 能力边界与契约修正（2026-11-29）

- `PolicyServiceAware` / `PolicyServices`：sync、command pool、allocator、cull 的 Vulkan 服务初始化集中到通用接口；`Renderer` 不再按具体策略类型做 `dynamic_cast`。
- `CommandBuffer::capabilities()` + `CommandCapability`：compute/indirect/query/secondary 能力可显式查询；layout-aware `bindMaterial` 改为纯虚，移除静默 fallback。
- `AllocatorPolicy::isAvailable()`；VMA 不可用时返回 `UnavailableVmaAllocatorPolicy`，不再伪装成可用的 `VmaAllocatorPolicy`。
- `VulkanGraphBackendPasses.cpp` 拆分为 `VulkanGraphBackendMultiPass.cpp`、`VulkanGraphBackendTransitions.cpp`、`VulkanGraphBackendSwapchain.cpp`。
- 验证：Debug `-L cpu` 439/439；Debug/Release `-L samples` 81/81；Release `-L policy` 13/13。

### 9.3 样例、编码与 depth resolve（2026-11-29）

- `samples/common/Passes.h` 拆出 `FullscreenPasses.h`；`showcase`、`shadow_demo` 完成迁移，`postfx_gallery` 的 scene/fullscreen/MSAA/display passes 完成迁移。
- `TODO.md` 统一为 UTF-8，历史乱码已清理。
- 核心 MSAA 增加 depth resolve：`PassBuilder::resolveDepth()`、`DepthResolveMode`、`DeviceCapabilities::depth_resolve`；dynamic rendering 支持深度 resolve attachment。
- `postfx_gallery` 的 4x MSAA 路径同时 resolve color 与 depth，并在 Debug 验证层下通过。

### 9.4 内部头与 ResourceView 约束（2026-11-29）

- `include/loom/internal/*` 已不存在；内部头位于 `src/private/loom/internal`，通过 PRIVATE include 目录暴露给库内部和契约测试，安装规则只复制公开 `include/loom`。
- `BorrowedResource` 构造函数改为 `explicit`，禁止 `ResourceView<T> view = raw_ptr` 这类隐式生命周期假设。
- 新增 `Resource` 契约测试：裸指针拒绝、null borrow/shared、move-only 所有权、view 不延长 shared 生命周期。
