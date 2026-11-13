# ADR-023：Texture / Buffer 保持单所有者，RefCount 暂不接入图形资源

| 状态 | Accepted（2026-11-12） |
| --- | --- |
| 关闭 | `RefCountLifetimePolicy` 已实现，但 `Texture` / `Buffer` 没有共享所有权路径 |
| 决策 | `Texture` / `Buffer` 继续由 `RenderGraph` / 后端单所有者持有；`RefCountLifetimePolicy` 作为可选工具保留，暂不接入图形资源 |
| 影响 | `07` §3.3 / §9 / §14；`06` §2.2；`TODO` 阻塞项 |

## 1. 背景

`Texture` / `Buffer` 目前是 `RenderGraph` 的 token：图在 `compile()` 时创建 GPU 资源，
在 `clear()` / 析构时销毁；`TextureHandle` / `BufferHandle` 是 `ResourceView`，不拥有资源。
`RefCountLifetimePolicy` 已提供 `retain` / `release`，但没有任何图形资源走共享所有权路径。

## 2. 问题

- 若让 `Texture` / `Buffer` 自带引用计数，需要同时改造 `RenderGraph`、后端销毁回调、
  `Material::setTexture` / `setStorage` 以及 `ResourceView` 的失效规则。
- 当前使用场景中，资源都限定在单个图内；跨图 / 跨材质共享还没有真实需求。
- 过早引入共享所有权会让“图结束时资源一定可销毁”的简单心智模型变复杂。

## 3. 备选方案

| 方案 | 做法 | 结论 |
| --- | --- | --- |
| **A（采纳）** | 保持单所有者；RefCount 策略保留但不接入图形资源 | 与当前用法一致；失效规则清晰 |
| B | `Texture` / `Buffer` 改为 `shared_ptr` 所有权 | 需要重写句柄与销毁时序，且当前无需求 |
| C | 为 `Texture` / `Buffer` 增加原子引用计数 | 后端 destroy 回调与图生命周期耦合，复杂度高 |
| D | 删除 `RefCountLifetimePolicy` | 未来可能需要；保留成本很低 |

## 4. 决策

- `Texture` / `Buffer` 的生命周期仍由 `RenderGraph` 拥有；句柄只能在图有效期内使用。
- `RefCountLifetimePolicy` 继续作为独立策略存在，`retain` / `release` 契约保持不变。
- 当出现真实共享需求（例如多个图共享 GPU 纹理、材质跨图引用、外部资源注入）时，
  再新增 `SharedTexture` / `SharedBuffer` 或资源级引用计数，并单独写 ADR。

## 5. 契约

- `TextureHandle` / `BufferHandle` 不拥有底层对象；`RenderGraph::clear()` 后失效。
- `Material::setTexture` / `setStorage` 只保存非拥有视图；材质必须在使用该资源的图有效期内被消费。
- `RefCountLifetimePolicy` 可被使用者用于自管资源，但框架不会为 `Texture` / `Buffer` 自动调用它。
- 新增共享资源模型前不得假设句柄可跨图或跨帧持有。

## 6. 影响

| 维度 | 影响 |
| --- | --- |
| 公开类型 | 无变化 |
| 兼容性 | 无变化；RefCount 策略契约测试已存在 |
| 验收 | `LifetimePolicy.RefCount*` 测试；`RenderGraph` / `Renderer` 现有资源生命周期测试 |
| 文档回写 | `07` §3.3 / §9 / §14；`06` §2.2；`TODO` |
