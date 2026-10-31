# ADR-017：Material 负责 pipeline 绑定，移除 `CommandBuffer::bind_pipeline`

| 项 | 内容 |
| --- | --- |
| 状态 | Accepted（2026-10-31） |
| 关闭 | `07` §4.5 中 `bind_pipeline` 与 `bind_material` 的职责重叠 |
| 决策 | 删除 `CommandBuffer::bind_pipeline`；`bind_material` 同时绑定 pipeline 与 descriptor set |
| 影响 | `07` §3.3、§4.5、§10、§14；`05` §7；`adr/README.md` |

## 1. 背景

`07` §3.3 的 `Material` 已经暴露 `pipeline()` 与 `bindings()`；`07` §4.5 的 `CommandBuffer` 同时有 `bind_pipeline(PipelineHandle)` 和 `bind_material(MaterialHandle)`。两者都能改变后续 draw 使用的管线，但没有定义谁先谁后、以及 `bind_pipeline` 是否绕过 Material 的 descriptor 约定。

## 2. 问题

- 先 `bind_pipeline` 再 `bind_material`、或反之，管线与 descriptor 可能来自不同材质，状态不一致。
- `bind_pipeline` 允许使用者绕过 `Material` 的 descriptor 集合，违反 ADR-005 / ADR-010 的“Material 是可变绑定集”。
- 同一个目的有两个公开入口，使用者需要记忆调用顺序；契约测试也无法同时覆盖两条路径而不产生歧义。

## 3. 备选方案

| 方案 | 做法 | 否决理由 |
| --- | --- | --- |
| **A（采纳）** | 删除 `bind_pipeline`；`bind_material` 原子地绑定 pipeline + descriptor | — |
| B | 保留两者，文档规定先 `bind_material` 再 `bind_pipeline` | 仍有两个入口；顺序约束无法由类型系统表达，容易误用 |
| C | 只保留 `bind_pipeline`，descriptor 由使用者手动绑定 | 违反 ADR-005 / ADR-010；把 descriptor 管理推回使用者 |
| D | 保留 `bind_pipeline` 但标记 deprecated / no-op | 留下 API 债务；no-op 会让错误静默 |

## 4. 决策

- 从 `CommandBuffer` 删除 `void bind_pipeline(PipelineHandle);`。
- `bind_material(MaterialHandle)` 成为唯一的公开材质绑定入口：它同时绑定该材质的 pipeline 与全部 descriptor set。
- `Material::pipeline()` 仍然保留，用于身份比较、排序键或查询；它不是绑定入口。
- 需要绕过 `Material` 直接绑定原生 pipeline 时，使用 `escape_hatch()`；状态与同步责任由使用者承担（R5）。

## 5. 契约

- `bind_material(MaterialHandle)` 之后，下一次 `draw` / `draw_indexed` 使用该材质的 pipeline 与 descriptor set，直到下一次 `bind_material`。
- 公开 API 不提供单独绑定 pipeline 的方法；`PipelineHandle` 不能直接传给 `CommandBuffer` 的绑定接口。
- `bind_material` 使用的 `PipelineHandle` 必须由 `Material::pipeline()` 提供，或通过 `Material` 的创建路径解析；不得与另一个 `Material` 的 descriptor 混用。
- 自定义 `SubmitPolicy` 若需要不依赖 `Material` 的绘制，必须通过 `escape_hatch()` 获取原生命令缓冲并自行绑定；高层的 `draw` 路径始终经过 `bind_material`。
- `escape_hatch()` 录制的管线绑定不在框架的状态追踪范围内；框架不会为其补 descriptor 或屏障。

## 6. 影响面

| 维度 | 影响 |
| --- | --- |
| 公开类型 | 删除一个 `CommandBuffer` 成员函数；不新增公开类型 |
| 兼容性 | 源码不兼容：直接调用 `bind_pipeline` 的代码必须改用 `bind_material` 或 `escape_hatch()` |
| 验收样本 | 04 / 08 均未使用 `bind_pipeline`，无需修改；契约测试新增 `BindMaterialBindsPipeline` |
| 文档回写 | `07` §3.3 / §4.5 / §10 / §14；`05` §7；`adr/README.md` |

## 7. 与五条信念的对照

- **场景是数据，渲染是工作图**：绑定属于工作图的录制细节，不属于场景数据。
- **给选择，不给决定**：高层只保留 `bind_material` 一条安全路径；需要原生控制时 `escape_hatch()` 仍然存在。
- **默认值有主见，逃生舱必须存在**：默认路径不让使用者手动管理 descriptor；逃生舱保留原生绑定能力。
- **契约先于实现**：`bind_material` 的原子语义写成可测试条款，避免“两个入口谁先谁后”的隐式约定。
- **可调试性是架构的一部分**：单一绑定入口让状态追踪与验证层错误更容易定位。

## 8. 验收

契约测试（`test/contract/command_buffer_contract.h`）：

| 测试项 | 断言 |
| --- | --- |
| `BindMaterialBindsPipeline` | `bind_material` 后下一次 draw 使用该材质的 pipeline 与 descriptor |
| `NoSeparatePipelineBinding` | 公开头文件中不存在 `CommandBuffer::bind_pipeline`（编译期/符号检查） |

集成验收：04 / 08 的样例在删除 `bind_pipeline` 后仍可对着 stub 头文件编译。
