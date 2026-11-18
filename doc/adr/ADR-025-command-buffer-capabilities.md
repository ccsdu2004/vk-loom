# ADR-025：CommandBuffer 能力拆分与显式失败

| 项 | 内容 |
| --- | --- |
| 状态 | Accepted（2026-11-18） |
| 决策 | 保留核心录制接口，compute / indirect / query / secondary 改为可选能力接口；删除静默空实现 |
| 影响 | `CommandBuffer`、`SubmitPolicy`、`RendererResourceService`、契约测试、`07` §4.5 / §10 / §14 |

## 1. 背景

`CommandBuffer` 当前同时承担：

- 顶点 / 索引 / 实例绑定；
- material / compute material 绑定；
- 直接、索引、实例与间接绘制；
- compute dispatch；
- query reset / begin / end；
- secondary command buffer 执行；
- viewport / scissor；
- debug marker；
- 原生命令缓冲逃生舱。

这些能力的后端支持程度不同，但接口用默认空实现掩盖了差异：调用 compute、间接绘制或 query 时，即使后端不支持，也可能得到“成功但什么都没发生”的结果。

## 2. 问题

- **里氏替换**：派生类可以“实现”接口但不执行命令，调用方无法依赖接口承诺。
- **接口隔离**：只做简单绘制的测试 fake 也被迫面对 compute、query、indirect 等概念。
- **可调试性**：静默丢弃命令比编译错误或显式错误更难定位。
- **后端泄漏**：`drawIndexedIndirect` / `drawIndirect` 的默认 stride（20 / 16）是 Vulkan 命令布局，出现在核心抽象上。
- **实例绑定约定**：`bindInstanceBuffer` 固定使用 binding 1，但调用方无法在签名上看到这个约束。

## 3. 备选方案

| 方案 | 做法 | 结论 |
| --- | --- | --- |
| **A（采纳）** | `CommandBuffer` 只保留核心录制方法；可选能力通过独立接口暴露，能力接口指针为空表示不支持 | 保留单一入口，同时让“不支持”在类型层面可见 |
| B | 继续保持单接口，所有方法改为纯虚，并增加 `capabilities()` 查询 | 所有 fake/后端仍被迫实现全部方法；胖接口问题不变 |
| C | 保留默认空实现，但增加 `supportsCompute()` 等查询 | 调用方仍可能忘记检查；静默失败路径仍然存在 |
| D | 删除 `CommandBuffer`，策略直接使用后端类型或自由函数 | 核心策略会依赖具体后端；违反策略与后端解耦方向 |

## 4. 决策

### 4.1 核心接口

`CommandBuffer` 只保留所有后端都必须支持的核心录制能力：

- `bindVertexBuffer` / `bindIndexBuffer`；
- `bindInstanceBuffer(binding, buffer, offset)`：binding 显式传入，不再隐式固定为 1；
- `bindMaterial`；
- `draw` / `drawIndexed`；
- `setViewport` / `setViewports`、`setScissor` / `setScissors`；
- `debugMarkerBegin` / `debugMarkerEnd`；
- `escapeHatch`。

这些方法改为纯虚或显式实现，不得用空实现伪装支持。

### 4.2 可选能力接口

新增以下可选接口：

```cpp
class ComputeCommands {
public:
    virtual ~ComputeCommands() = default;
    virtual void bindComputeMaterial(MaterialHandle material) = 0;
    virtual void dispatch(uint32_t group_count_x, uint32_t group_count_y = 1,
                          uint32_t group_count_z = 1) = 0;
};

class IndirectDrawCommands {
public:
    virtual ~IndirectDrawCommands() = default;
    virtual void drawIndexedIndirect(BufferHandle buffer, uint64_t offset,
                                     uint32_t draw_count,
                                     uint32_t stride) = 0;
    virtual void drawIndirect(BufferHandle buffer, uint64_t offset,
                              uint32_t draw_count, uint32_t stride) = 0;
};

class QueryCommands {
public:
    virtual ~QueryCommands() = default;
    virtual void resetQueryPool(QueryPoolHandle pool, uint32_t first,
                                uint32_t count) = 0;
    virtual void beginQuery(QueryPoolHandle pool, uint32_t index) = 0;
    virtual void endQuery(QueryPoolHandle pool) = 0;
};

class SecondaryCommands {
public:
    virtual ~SecondaryCommands() = default;
    virtual void executeCommands(RecordedCommandsHandle commands) = 0;
};
```

`CommandBuffer` 通过访问器暴露这些能力：

```cpp
class CommandBuffer {
public:
    virtual ComputeCommands* computeCommands() noexcept { return nullptr; }
    virtual IndirectDrawCommands* indirectDrawCommands() noexcept {
        return nullptr;
    }
    virtual QueryCommands* queryCommands() noexcept { return nullptr; }
    virtual SecondaryCommands* secondaryCommands() noexcept { return nullptr; }
};
```

返回 `nullptr` 表示后端不支持该能力。调用方必须先检查指针，不得在空指针上调用。

### 4.3 删除静默空实现

- 从 `CommandBuffer` 删除 `bindComputeMaterial`、`dispatch`、`drawIndexedIndirect`、`drawIndirect`、`executeCommands`、`resetQueryPool`、`beginQuery`、`endQuery` 的默认空实现。
- 间接绘制必须显式传入 stride；不再提供 20 / 16 默认值。
- `setViewports` / `setScissors` 不再回退到第一个 viewport / scissor；后端必须实现多 viewport/scissor。
- 测试 fake 可以返回 `nullptr` 表示不支持，但核心绘制方法必须真实实现。

## 5. 契约

- `SubmitPolicy` 的间接绘制路径必须检查 `indirectDrawCommands()`；为空时回退 CPU 提交或报告给策略上下文。
- compute 材质与 dispatch 必须通过 `computeCommands()`；为空时调用方不得假设命令被执行。
- query 录制必须通过 `queryCommands()`；为空时不创建 query 结果承诺。
- secondary command buffer 执行必须通过 `secondaryCommands()`。
- `bindInstanceBuffer` 的 binding 由调用方显式提供；`MaterialDesc::instance_layout` 的约定仍由材质声明决定。
- 原生能力仍只通过 `escapeHatch()` 暴露；能力接口不替代逃生舱。
- 新增能力接口不持有 `Renderer` / `RenderGraph`，保持策略只接收 `CommandBuffer` / `FrameContext` / `SubmitContext`。

## 6. 影响

| 维度 | 影响 |
| --- | --- |
| 公开类型 | 新增 `ComputeCommands` / `IndirectDrawCommands` / `QueryCommands` / `SecondaryCommands`；`CommandBuffer` 新增访问器并删除可选方法 |
| 源码兼容性 | 不兼容：compute / indirect / query / secondary 调用点必须改为能力接口路径；`bindInstanceBuffer` 需要显式 binding |
| 实现 | `VulkanCommandBuffer` 同时实现可选能力接口并通过访问器返回 `this`；不支持的测试 fake 返回 `nullptr` |
| 策略 | `SubmitPolicy` 的 GPU-driven 与 compute 路径改用能力接口；CPU 路径不变 |
| 验收 | `CommandBufferContract`、`SubmitPolicyContract`、`RendererContract` 增加能力与回退用例 |
| 文档回写 | `07` §4.5 / §10 / §14；`09` 的接口约束；`12-LOOM-INTERFACE-REVIEW.md` 的执行记录 |

## 7. 与五条信念的对照

- **契约先于实现**：能力是否支持由接口指针表达，而不是由空实现猜测。
- **可调试性是架构的一部分**：不再静默丢弃 compute / indirect / query 命令。
- **给选择，不给决定**：核心路径保持简单；需要 compute、query 或间接绘制时显式选择能力接口。
- **默认值有主见，逃生舱必须存在**：核心绘制有明确默认；原生能力仍走 `escapeHatch()`。
- **场景是数据，渲染是工作图**：能力拆分只影响命令录制，不把场景或后端语义带入策略接口。

## 8. 验收

- `CommandBufferContract` 覆盖核心方法纯虚、能力访问器空/非空、`bindInstanceBuffer` 显式 binding。
- `SubmitPolicyContract` 覆盖间接绘制能力为空时的回退路径。
- `RendererContract` 覆盖 compute / query 能力可用与不可用两种路径。
- `09` 的接口约束检查公开头文件不再存在可选方法的默认空实现。
- 所有现有 `CommandBuffer` fake 在迁移后必须显式声明支持的能力，而不是继承空实现。

## 9. 落地顺序

1. 新增能力接口与访问器，保留旧方法一个迁移周期。
2. 更新 `VulkanCommandBuffer`、`RendererResourceService`、`SubmitPolicy` 与测试 fake。
3. 删除旧可选方法与默认 stride，更新契约测试和文档。
4. 运行 `doc_check`、`CommandBufferContract`、`SubmitPolicyContract`、`RendererContract` 与相关 sample。
