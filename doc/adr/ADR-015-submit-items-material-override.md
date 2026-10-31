# ADR-015：`submit_items()` 的 per-pass 材质覆盖

| 项 | 内容 |
| --- | --- |
| 状态 | Accepted（2026-10-31） |
| 关闭 | `08-LOOM-LARGESCENE.md` §11 **G6** |
| 决策 | `PassBuilder::submit_items(MaterialHandle override_material = {})` + `SubmitContext::override_material` |
| 影响 | `07` §7.0、§7.1、§9、§10、§13.3、§14；`06` §2.3、§2.11；`08` §11、§12 |

## 1. 背景

多 pass 渲染的常见形态是：同一批几何体先以 depth-only 材质写入 shadow map，再以完整材质写入颜色附件。`RenderItem::material` 是**逐 item** 的，`SubmitContext` 只暴露这一个材质；`submit_items()` 没有按 pass 覆盖材质的入口。

于是 shadow pass 要么被迫为每个 item 复制一份 `RenderItem` 并改写 `material`（O(n) 拷贝与分配），要么得为每个 pass 写一个自定义 `SubmitPolicy`（把“换材质”混进提交策略，偏离策略职责）。

## 2. 问题

- `PassBuilder` 无法表达“本 pass 的这批 item 统一使用另一个材质”。
- 若靠复制 / 改写 items，破坏了“items 是 `CullPolicy` 处理后的可见集”这一不变量，也把 O(n) 成本塞进每帧热路径。
- 若靠 per-pass `SubmitPolicy`，材质覆盖与排序、批处理、间接绘制耦合在一起，策略无法独立复用。
- `RenderItem` 是值语义且被 `SubmitPolicy` 只读消费；框架不应在提交阶段悄悄替换它的字段。

## 3. 备选方案

| 方案 | 做法 | 优点 | 否决理由 |
| --- | --- | --- | --- |
| **A（采纳）** | `submit_items(override_material)`；`SubmitContext` 携带覆盖材质 | 零拷贝；显式；策略仍负责绑定；无新公开类型 | — |
| B | 复制并改写 `RenderItem::material` 后提交 | 不改 API | O(n) 拷贝与分配；破坏“items 不可变”的契约；100k 场景不可接受 |
| C | `PassBuilder::set_material()` 隐式状态，`submit_items()` 读取 | 少一个参数 | 隐式状态容易漏设；同一 pass 内多次 `submit_items()` 的批次语义变得含糊 |
| D | 新增 `SubmitFilter` / `std::function<bool(const RenderItem&)>` | 可同时做材质筛选与 item 子集筛选 | 新增公开类型与逐 item 回调；本缺口只需要材质覆盖，属于过度设计 |
| E | 按 `layer_mask` 过滤 item 子集 | 零拷贝 | 与 G6 的“换材质”不是同一问题；子集筛选留待后续 ADR，避免一次扩张两个契约面 |

## 4. 决策

`PassBuilder` 的签名改为：

```cpp
void submit_items(MaterialHandle override_material = {});
```

`SubmitContext` 增加一个字段：

```cpp
struct SubmitContext {
    CommandBuffer&               command_buffer;
    const FrameParams&           frame_params;
    const FrameContext&          frame;
    std::span<const RenderItem>  items;
    MaterialHandle               override_material;   // 空视图 = 使用 item.material
};
```

- `override_material` 为空（默认构造的 `ResourceView`）时，保持现有行为：逐个使用 `item.material`。
- `override_material` 非空时，本次 `submit_items` 调用中的**所有** item 都用它绘制。
- 覆盖只影响材质绑定，不改变 items 的集合、数量或顺序；`CullPolicy` 的结果不变。
- `SubmitPolicy` 仍负责把材质解析为 descriptor / pipeline：它读取 `override_material`，而不是由框架替换 item 字段。

## 5. 契约

- `submit_items()` 的实参只在本次调用内有效；不在 pass 上保存“当前材质”状态。同一 pass 内多次调用可以各自带不同的覆盖材质。
- `override_material` 不改变 `SubmitContext::items` 的内容；`RenderItem` 不被修改，items 的 span 不被重排。
- 非空覆盖材质与空视图的分支由 `SubmitPolicy` 决定，但**结果必须一致**：空视图时绑定 `item.material`，非空时绑定 `override_material`。
- `SubmitPolicy` 的逐 item `world_transform` 写入（ADR-016）落在**实际绑定的材质**上：空视图写 `item.material` 的逐 item binding，非空视图写 `override_material` 的逐 item binding。
- 覆盖材质必须声明 `MaterialDesc::uniform_buffers` 中的逐 item binding（若当前 `SubmitPolicy` 会写入 `world_transform`）；未声明时策略跳过并记录警告，与普通材质一致。
- 使用者负责保证覆盖材质与 mesh 的 `VertexLayout` 兼容；不兼容属于使用错误，debug 验证层应报告管线 / 顶点布局不匹配。
- `items` 来自 `CullPolicy` 的可见集；材质覆盖不触发重新剔除，也不改变 `sort_key` 的语义。
- item 子集筛选（按 `layer_mask` 或谓词）**不在本 ADR 范围**；`layer_mask` 仍不由默认策略解释（`08` §5.2）。需要时另走 ADR，保持加法兼容。

## 6. 影响面

| 维度 | 影响 |
| --- | --- |
| 公开类型 | `PassBuilder::submit_items` 增加一个带默认值的参数；`SubmitContext` 增加一个字段；**不新增公开类型** |
| 策略契约 | `SubmitPolicy` 增加第 ⑦ 条：必须遵守 `override_material`；条款数 6 → 7 |
| 兼容性矩阵 | 无变化；材质覆盖不是策略点 |
| 源码兼容 | `SubmitContext` 由框架构造、使用者不构造，增加带默认值的字段不破坏使用者源码；`submit_items()` 无参调用继续有效 |
| 验收样本 | shadow + forward 双 pass；`submit_policy_contract` 新增测试项 |
| 文档回写 | `07` §7.0 / §7.1 / §9 / §10 / §13.3 / §14；`06` §2.3 / §2.11；`08` §11 / §12 |

## 7. 与五条信念的对照

- **场景是数据，渲染是工作图**：材质覆盖是“这一 pass 怎么画”的声明，不污染场景数据。
- **给选择，不给决定**：是否覆盖、覆盖成什么材质由使用者决定；框架只提供入口。
- **默认值有主见，逃生舱必须存在**：无参调用保持原行为；需要多 pass 时显式传入覆盖材质。
- **契约先于实现**：覆盖规则、items 不变性、逐 item binding 的落点都写成可测试条款。
- **可调试性是架构的一部分**：覆盖材质与批次一一对应，`export_json` 可标注每个 `submit_items` 批次的材质来源。

## 8. 验收

契约测试（`test/contract/submit_policy_contract.h`）：

| 测试项 | 断言 |
| --- | --- |
| `SubmitPolicyHonorsMaterialOverride` | 覆盖材质非空时，策略绑定覆盖材质而非 `item.material` |
| `SubmitItemsKeepsItemSet` | 覆盖前后 items 的数量、顺序与内容不变 |
| `OverrideWritesPerItemBinding` | `world_transform` 写入覆盖材质的逐 item binding |
| `OverrideWithoutBindingWarns` | 覆盖材质未声明逐 item binding 时跳过并记录警告 |

集成验收：`integration/multi_pass` 的 shadow + forward 双 pass，shadow 使用 depth-only 覆盖材质，最终图像与单 pass forward 一致。
