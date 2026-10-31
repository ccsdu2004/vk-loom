# ADR-014：自定义图的 swapchain 输出声明

| 项 | 内容 |
| --- | --- |
| 状态 | Accepted（2026-10-31） |
| 关闭 | `08-LOOM-LARGESCENE.md` §11 **G5** |
| 决策 | `PassBuilder::write_swapchain()` |
| 影响 | `07` §7.1、§7.2、§10、§13.3、§14；`06` §2.9；`04` Q6；`08` §11、§12 |

## 1. 背景

`Renderer` 拥有 swapchain 的获取与呈现；`RenderGraph` 只描述 pass 与资源。`PassBuilder` 目前能创建离屏纹理、深度与缓冲，也能对它们 `read` / `write`，但**没有任何声明能把某个 pass 的结果写到当前帧的 swapchain 图像上**。

`Simple` / `Compatible` / `LargeScene` 注入的默认 forward pass 隐式做了这件事；`Expert` 不注入默认 pass，使用者的自定义多 pass 图（例如 shadow + forward）因此无法表达“最后写屏”。

## 2. 问题

- 依赖分析不知道哪个 pass 是呈现源，无法保证它排在其读取资源的生产者之后。
- 后端无法为 swapchain 图像插入 `COLOR_ATTACHMENT_OPTIMAL → PRESENT_SRC_KHR` 的布局转换。
- `Expert` profile 下没有默认 forward pass，使用者没有合法的写屏入口。
- 若靠“最后一个 pass 隐式写屏”，错误只能表现为画面异常，而不是 `compile()` 的明确失败，违反“契约先于实现”。

## 3. 备选方案

| 方案 | 做法 | 优点 | 否决理由 |
| --- | --- | --- | --- |
| **A（采纳）** | `PassBuilder::write_swapchain()` | 无新公开类型；显式；可在 `compile()` 校验 | — |
| B | `RenderGraph::swapchain_handle()` 返回 `TextureHandle`，再 `write()` | 与其他资源同构；可用于 `read()` | swapchain 图像索引是**帧状态**，不是图状态；句柄跨帧/跨 resize 失效；诱导使用者采样当前帧输出（未定义行为） |
| C | `PassBuilder::set_present_target(...)` | 名字直白 | 需要传入目标，多一层可传错的东西；与 B 相同的句柄生命周期问题 |
| D | 隐式最后 pass / 最高优先级 pass 写屏 | 零 API | 依赖声明顺序或隐式约定；compute pass 无法区分；错误不可诊断 |

## 4. 决策

在 `PassBuilder` 上新增：

```cpp
void write_swapchain();
```

语义：

- 声明**当前帧的 swapchain 图像**是本 pass 的颜色附件，并且本 pass 是图的呈现源。
- 一个 pass 最多调用一次；**一个图恰好有一个 pass 调用它**。
- 不返回句柄。swapchain 图像不进入 `ResourceHandle`，不能被 `read()` / `write()` / 采样。
- 深度附件不在本 ADR 的范围内：沿用 `RenderGraph` 持有深度附件（ADR-006），需要深度的 pass 仍在同一 pass 内 `create_depth()` 并 `write()`。
- 需要后处理时，先渲染到 `create_texture` 的中间纹理，再由最终 pass 读取该纹理并调用 `write_swapchain()`。

## 5. 契约

- `write_swapchain()` 只在**定义期**（`add_pass` 的 lambda 内）可调用；在 `compile()` / `execute()` 期间调用是未定义行为（debug 断言）。
- **零个输出**：图中没有任何 pass 调用 `write_swapchain()` → `compile()` 返回 `false`，日志包含 `"render graph has no swapchain output"`。
- **多个输出**：多于一个 pass 调用 `write_swapchain()` → `compile()` 返回 `false`，日志包含 `"render graph has multiple swapchain outputs"`。
- 同一个 pass 内重复调用 `write_swapchain()` → `compile()` 返回 `false`。
- 呈现源 pass **不必是定义顺序中的最后一个**；依赖分析只保证它排在它所读取资源的生产者之后。它之后的离屏 pass 不会影响本帧呈现结果。
- 布局：呈现源 pass 执行前由框架转为 `COLOR_ATTACHMENT_OPTIMAL`，执行后转为 `PRESENT_SRC_KHR`；`Renderer` 在该 pass 完成后才提交 present。
- 与 `set_callback` 组合时，框架仍负责附件绑定与布局转换；回调只录制绘制命令，不得自行 begin/end render pass 或改变附件布局。
- swapchain resize / 重建：声明与图像索引无关；`Renderer` 在 `begin_frame` 重建后自动绑定新图像，**不需要** `add_pass` 或 `clear()`。
- `export_dot()` / `export_json()` 输出一个隐式 `swapchain` 汇点节点，以及从呈现源 pass 到 present 的边。
- 默认 forward pass（`Simple` / `Compatible` / `LargeScene`）内部调用 `write_swapchain()`；`Expert` 不注入，使用者必须显式调用。
- 纯离屏图（没有任何 swapchain 输出的图）**不在本 ADR 的支持范围**：`Renderer` 绑定窗口，交互式渲染必须有且仅有一个呈现源。若将来需要离屏 `Renderer`，另走 ADR。

## 6. 影响面

| 维度 | 影响 |
| --- | --- |
| 公开类型 | `PassBuilder` 新增一个成员函数；其他公开类型不变，**不新增公开类型** |
| 兼容性矩阵 | 无变化；`write_swapchain()` 不是策略点，不影响 8 个策略的组合校验 |
| 源码兼容 | 新增函数，源码兼容；`Expert` 的自定义图若缺少调用，从“画面错误”变为 `compile()` 失败 |
| 验收样本 | shadow + forward 双 pass；`render_graph_contract` 新增 4 个测试项 |
| 文档回写 | `07` §7.1 / §7.2 / §10 / §13.3 / §14；`06` §2.9；`04` Q6；`08` §11 / §12 |

## 7. 与五条信念的对照

- **场景是数据，渲染是工作图**：写屏是图的输出边，不是场景属性；场景侧仍然只有扁平 `RenderItem`。
- **给选择，不给决定**：是否自定义图由使用者决定；是否写屏仍需显式声明，框架不猜。
- **默认值有主见，逃生舱必须存在**：默认 profile 的 forward pass 自动声明写屏；`Expert` 可以完全自定义。
- **契约先于实现**：零输出 / 多输出在 `compile()` 阶段失败，不靠画面猜。
- **可调试性是架构的一部分**：`export_dot` / `export_json` 暴露 swapchain 汇点与 present 边。

## 8. 验收

契约测试（`test/contract/render_graph_contract.h`）：

| 测试项 | 断言 |
| --- | --- |
| `RequiresSingleSwapchainOutput` | 恰好一个输出的图 `compile()` 成功 |
| `RejectsMissingSwapchainOutput` | 零输出时 `compile()` 返回 `false` |
| `RejectsDuplicateSwapchainOutput` | 两个 pass 调用时 `compile()` 返回 `false` |
| `ExportContainsSwapchainSink` | `export_dot` / `export_json` 包含 swapchain 汇点与 present 边 |

集成验收：`integration/multi_pass` 的 shadow + forward 双 pass，在验证层下无错误，最终图像可见。
