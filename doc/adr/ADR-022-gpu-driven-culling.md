# ADR-022：GPU-driven 剔除与 indirect 提交

| 状态 | Accepted（2026-11-08） |
| --- | --- |
| 关闭 | `LargeScene` 需要把剔除与提交从 CPU 移到 GPU，且保持无 compute 设备可运行 |
| 决策 | 新增内部 `GpuDrivenBackend`；`GpuCullPolicy` 通过 compute 写逐 item indirect 命令；`GpuDrivenSubmitPolicy` 消费 indirect 命令；无后端时回退 CPU |
| 影响 | `07` §3.1 / §4.5 / §14；`06` §2.6；`08` LargeScene；`adr/README` |

## 1. 背景

`Profile::LargeScene` 装配 `GpuDrivenSubmitPolicy` + `GpuCullPolicy`。CPU 视锥剔除在
大场景下会产生逐 item 的提交开销，因此需要：

- 剔除在 compute shader 中完成；
- 剔除结果直接写成 GPU 可消费的间接绘制命令；
- 无 compute 队列或 compute 资源创建失败时，仍能退回 CPU 视锥剔除。

## 2. 问题

- `CullPolicy` 的公开契约是输出可见索引列表，不能直接暴露 Vulkan 间接命令。
- 间接命令必须与 `RenderItem` 顺序一一对应，`SubmitPolicy` 才能正确选择材质与 mesh。
- 索引与非索引 mesh 需要不同的间接命令布局，但应共用同一块逐 item 缓冲。
- compute 写入与 indirect 读取之间需要显式屏障。
- 每帧槽位复用必须与 command pool / fence 槽位一致，避免覆盖 GPU 仍在读取的数据。

## 3. 备选方案

| 方案 | 做法 | 结论 |
| --- | --- | --- |
| **A（采纳）** | 内部后端生成逐 item 间接命令；公开策略只暴露命令缓冲句柄与 stride | 保持公开契约不依赖 Vulkan；可回退 CPU |
| B | 公开 `VkDrawIndexedIndirectCommand` 数组 | 违反 R5，且把后端类型泄漏到策略接口 |
| C | GPU 剔除后回读可见索引到 CPU | 引入 GPU→CPU 同步，抵消 GPU-driven 收益 |
| D | 只支持索引 mesh | 非索引 mesh 无法正确剔除/提交 |

## 4. 决策

新增内部接口（`src/private/loom/internal/GpuDriven.h`）：

```cpp
struct GpuDrivenFrame {
    BufferHandle visible_indices;
    BufferHandle indirect_commands;
    uint32_t     command_capacity = 0;
    uint32_t     indirect_stride = 0;
    bool         valid = false;
};

class GpuDrivenBackend {
public:
    virtual bool ready() const noexcept = 0;
    virtual const GpuDrivenFrame& recordCull(
        CommandBuffer& command_buffer, std::span<const RenderItem> items,
        const FrameParams& params, const FrameContext& frame) = 0;
    virtual bool readbackCull(GpuDrivenReadback& result) = 0;
};
```

公开侧只增加数据字段：

```cpp
struct GpuCullResult {
    BufferHandle indirect_commands;
    uint32_t     indirect_stride = 0;
    bool         valid = false;
};

struct SubmitContext {
    // 原有字段...
    BufferHandle indirect_commands;
    uint32_t     indirect_stride;
    bool         gpu_culled;
};
```

- 每个输入 item 对应一个 5-uint 槽位（stride = 20 字节）。
  - 索引 item：`{indexCount, instanceCount, firstIndex, vertexOffset, firstInstance}`。
  - 非索引 item：前四个 uint 复用为 `{vertexCount, instanceCount, firstVertex, firstInstance}`；stride 20 对 `vkCmdDrawIndirect` 合法。
  - 被剔除 item 写入 0 count，命令仍保留在原位，索引与 `RenderItem` 顺序一致。
  - `firstInstance` 写入 item 在输入列表中的下标；配合 `SubmitContext::item_transforms`（mat4 SSBO），shader 用 `gl_InstanceIndex` 取逐 item transform，从而允许 storage-transform 材质合批
  - 连续、共享 mesh / material 且使用 per-instance transform 的 run 若全部可见，leader 槽位写入
    `instanceCount = run_length`、`firstInstance = leader_index`；非 leader 槽位保持 0。
    部分剔除时 leader 改为写逐 item 命令，保证可见性不变。
- compute 后端使用 host-visible + host-coherent 的 storage/indirect buffer；每帧槽位按
  `(frameIndex - 1) % kMaxFrames` 选择，与 command pool 槽位一致。
- 记录顺序：host 写入 items/planes/counter → `HOST → COMPUTE` 屏障 → dispatch →
  `COMPUTE_SHADER → DRAW_INDIRECT` 屏障。
- `GpuCullPolicy` 在 GPU 路径有效时把 `gpuResult()` 填充为 indirect 命令；否则执行 CPU 视锥剔除。
- `GpuDrivenSubmitPolicy` 仅在 `context.gpu_culled && indirect_commands && stride >= 20` 时走 indirect；
  否则回退 CPU sorted 路径。
- `GpuDrivenBackend::readbackCull()` 仅用于诊断/测试，内部会等待设备空闲。

## 5. 契约

- 间接命令数量与输入 item 数量一致，顺序一致。
- 被剔除项 `indexCount` / `vertexCount` 为 0；可见项非 0（mesh 本身为空时除外）。
- 索引与提交路径必须匹配：索引 mesh 使用 `drawIndexedIndirect`，非索引 mesh 使用 `drawIndirect`。
- 多实例合批只允许用于 per-instance transform 材质，且要求 `drawIndirectFirstInstance`；
  非 leader 槽位必须为 0，run 内出现剔除时不得合并。
- 公开 `CullPolicy` / `SubmitPolicy` 不包含 Vulkan 类型；命令缓冲以 `BufferHandle` 传递。
- 无 compute 设备或 GPU 资源创建失败时，行为等同于 `FrustumCullPolicy` + CPU sorted 提交。
- 后端不得在 GPU 仍可能读取某帧槽位时重写该槽位。
- `visible_indices` / `visible_count` 仅为诊断输出；热路径不依赖 CPU 回读。

## 6. 影响

| 维度 | 影响 |
| --- | --- |
| 公开类型 | `GpuCullResult`；`SubmitContext` 增加三个字段；不新增 Vulkan 类型 |
| 兼容性 | 纯增量；CPU 策略与自定义后端无需修改 |
| 验收样本 | `Renderer.LargeSceneRunsGpuDrivenFrames`、`Renderer.GpuDrivenReadbackReflectsCulling` |
| 文档回写 | `07` §3.1 / §4.5 / §14；`06` §2.6；`08` LargeScene；`adr/README` |

## 7. 与五条信念的对照

- **场景是数据，渲染是工作图**：间接命令是剔除阶段写出的数据，提交阶段按工作图消费。
- **给选择，不给决定**：GPU 路径与 CPU 回退共用同一组策略接口。
- **默认值有主见，逃生舱必须存**：默认 `FrustumCullPolicy` / CPU sorted 不变；GPU 路径由 `LargeScene` 显式选择。
- **契约先于实现**：命令顺序、零 count、索引/非索引布局与屏障顺序全部写入契约。
- **可调试性是架构的一部分**：`readbackCull()` 与 `visible_indices` 暴露可验证的剔除结果。

## 8. 验收

- `Renderer.LargeSceneRunsGpuDrivenFrames`：GPU-driven 路径连续运行多帧。
- `Renderer.GpuDrivenReadbackReflectsCulling`：校验可见项 `indexCount`、剔除项 0 count、
  `visible_count` 与 `visible_indices`。
- `SubmitPolicy.GpuDrivenUsesIndirectCommandsWhenProvided`：索引 mesh 走 `drawIndexedIndirect`。
- `SubmitPolicy.GpuDrivenUsesDrawIndirectForNonIndexedMeshes`：非索引 mesh 走 `drawIndirect`。
- `SubmitPolicy.GpuDrivenFallsBackWithoutIndirectCommands`：无命令时回退 CPU。
