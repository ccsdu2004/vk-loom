# 02. Loom 非目标

> 本文档明确 Loom **不做什么**。它是 `01-LOOM-PHILOSOPHY.md` §四的展开，也是拒绝功能请求的裁决依据。
>
> 与哲学文档冲突时以哲学文档为准；本文档只把“不做什么”写成可引用的清单。

------

## 1. 不做全功能游戏引擎

没有场景编辑器、物理、动画系统、UI 框架、音频、资源热重载管线。这些是应用层的事，Loom 只提供渲染基础。

**边界**：Loom 提供 `Camera`、`RenderItem`、`RenderGraph`；不提供 `Scene`、`Entity`、`Animator`、`Widget`。场景组织由使用者用树、ECS 或扁平数组自行决定。

------

## 2. 不做跨图形 API 抽象

这是 Vulkan 框架，不是 RHI。不抽象 D3D12 / Metal / WebGPU，也不承诺“同一份代码换后端”。

**理由**：跨 API 抽象会稀释 Vulkan 的显式控制优势，并与性能目标冲突。需要跨 API 的项目不应选 Loom。

------

## 3. 不追求在所有维度上超越成熟场景图框架

成熟框架在大规模静态场景管理（剔除、LOD、分页加载、GPU 驱动管线）上有长期积累。Loom 的“更好用”聚焦在：

- 多 pass 渲染的组织；
- 资源生命周期的自动化与可见性；
- 开发者体验（错误信息、图导出、契约测试）。

在这些维度之外，不承诺更好。

------

## 4. 不做“零配置”承诺

默认值有主见，但使用者仍需理解 Vulkan 的基本概念：命令缓冲、管线、同步、描述符。

**边界**：Loom 降低的是**架构决策的负担**，不是**图形学基础的门槛**。`Profile::Simple` 能让不懂策略的人跑起来，但不能让不懂 shader / SPIR-V 的人写出正确管线。

------

## 5. 不内置 shader，也不解析 SPIR-V 反射

- 不提供 `materials::solid_color()` 之类的内置材质 [ADR-001]。
- 不解析 SPIR-V reflection 推导 descriptor 布局 [ADR-003]；绑定完全由 `MaterialDesc` 显式声明。

**理由**：内置 shader 容易被误用为生产材质，并引入隐式二进制依赖；reflection 在 push constant、storage buffer、bindless 场景下不可靠。

------

## 6. 不把选择点无限扩张

每一层最多 3–4 个策略类，每个策略类最多 2–3 个关键参数。当前全局策略点为 **8 个**（见 `06-LOOM-CHOICE-POINTS.md`）。

**判断规则**：如果某个选择点需要“配置矩阵”才能表达，说明抽象层次错了——应下沉一层组合，而不是在上层堆枚举。

**暂缓项**：`RecordingPolicy` / `VisibilityPolicy` 不进入当前集合 [ADR-011]。

------

## 7. 不做隐式魔法

- 不自动补全未声明的 descriptor binding（验证层报错，框架不猜）。
- 不在 `submit` 时并行录制命令；命令录制由 `RenderGraph` 统一完成。
- 不通过 `Window` 反向通知 `Renderer` resize [ADR-009]；`Renderer` 在 `begin_frame` 主动检测。
- 不在 `MaterialDesc::requires_depth` 与自定义 pass 之间做隐式协商；深度附件归 `RenderGraph` [ADR-006]。

------

## 8. 不承诺跨版本 ABI 稳定（当前阶段）

在 1.0 之前，公开头文件可以发生破坏性变更，但每次变更必须：

1. 回写 `07-LOOM-DATA-CONTRACTS.md`；
2. 走 ADR；
3. 更新 `04-LOOM-HELLOWORLD.md` 的验收样本。

1.0 之后，删除字段或改变语义必须走弃用周期。

------

## 9. 不把工具链当“后续补充”

任何核心特性，如果没有对应的调试导出、文档与示例，**不算完成**（见 `01-LOOM-PHILOSOPHY.md` §五）。这条是“非目标”的镜像：我们不接受“先上功能、工具以后补”的交付方式。
