# ADR-029: 多子通道 MSAA resolve

| 项 | 内容 |
| --- | --- |
| 状态 | Accepted（2026-12-05） |
| 决策 | `SubpassDesc` 增加 `resolve_color` / `resolve_depth` / `depth_resolve_mode`；legacy 多子通道 render pass 使用 RenderPass2 支持每 subpass resolve |
| 影响 | `PassBuilder.h`、`GraphInternal`、`GraphValidator`、`VulkanGraphBackendMultiPass`、`subpass_demo`、`07` §7.1 |

## 上下文

此前多子通道（legacy render pass）强制 `samples = 1` 且禁止 resolve：`GraphValidator` 直接拒绝
"subpass MSAA is not supported"，`PassBuilder::resolve()` 也不能与 `setSubpasses()` 组合。
这使 G-buffer / deferred 等需要 MSAA 的多子通道场景无法表达。

## 决策

- `SubpassDesc` 新增 `TextureHandle resolve_color`、`TextureHandle resolve_depth`、
  `DepthResolveMode depth_resolve_mode`。
- 多子通道 render pass 改用 RenderPass2：每个 subpass 通过 `pResolveAttachments` 解析其
  颜色附件，通过 `VkSubpassDescriptionDepthStencilResolve` 解析深度。
- 附件采样数取自纹理 `sample_count`；resolve 目标为 single-sample，且不会被重复当作外部
  采样输入（按 token 去重为内部 resolve 附件）。
- 深度附件按 subpass 颜色采样数决定是否引用：单采样 subpass 不引用多采样深度。
- 校验器允许并校验 subpass 级 resolve（源多采样、目标 single-sample 同格式）；pass 级
  `resolve()` 仍不可与 `setSubpasses()` 混用。
- 屏障：subpass resolve 目标作为写资源参与屏障规划；subpass 间的 resolve→input 过渡由
  `VkSubpassDependency` 负责。

## 备选方案

| 方案 | 做法 | 否决理由 |
| --- | --- | --- |
| A（采纳） | `SubpassDesc` 增加 resolve 字段 + RenderPass2 | 表达力足够，兼容现有单采样多子通道 |
| B | 只允许整 pass 末尾 resolve | 无法表达 G-buffer 中间 resolve |
| C | 保持禁止，用户改用单 pass | 多子通道场景无法实现 |

## 后果

- 多子通道 + MSAA（含 per-subpass resolve）可用；`subpass_demo --mode msaa` 演示。
- 公开 `SubpassDesc` 增加字段（pre-1.0，source-compatible）；布局变化，无 ABI 承诺。
- 1.0 前需复核 resolve / input 的依赖与格式约束。

## 与五条信念的对照

- **契约先于实现**：resolve 语义写入 `07` §7.1。
- **给选择不给决定**：resolve 可选，普通多子通道行为不变。
