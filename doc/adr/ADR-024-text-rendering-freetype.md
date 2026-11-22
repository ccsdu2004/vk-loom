# ADR-024：文字渲染采用 FreeType 运行时字形图集

| 状态 | Accepted（2026-11-15） |
| --- | --- |
| 决策 | `loom-text` 使用 FreeType 运行时字形图集；普通位图 + `FT_RENDER_MODE_SDF`；不采用 MSDF 离线管线 |
| 影响 | `loom-text` 公开 API、`samples/common/FreeTypeText.h`、`samples/text_demo` / `ui_widgets`、`TODO` |

## 1. 背景

Loom 的示例需要英文 / 中文混排、任意字体、不同字号、颜色、粗体 / 斜体 / 下划线 / 删除线，以及 SDF 轮廓。文本能力已从示例辅助头抽取为 `loom-text` 扩展库，由 FreeType 在运行时生成字形图集。

离线 `msdf-atlas-gen` 路线（MSDF JSON + PNG）曾作为备选，但它需要外部工具、固定字形集和新的资产导入路径；Loom 不采用该方案，也不为其保留 TODO 或公开接口。

## 2. 备选方案

| 方案 | 结论 |
| --- | --- |
| **A（采纳）FreeType 运行时图集** | 支持任意字体与中文，零离线资产；启动时需要生成图集 |
| B 离线 MSDF 管线 | 不采用：需要 `msdf-atlas-gen`、JSON importer、固定字形集，与运行时任意字体目标冲突 |
| C stb_truetype | 依赖小，但字形 / 中文 / SDF 能力弱于 FreeType |
| D 独立 `loom::text` 扩展库 | 采用：示例与 UI 共享同一套字形、布局与 GPU 上传实现 |

## 3. 决策

- 文字能力位于 `loom-text`（`include/loom_ext/text/`），示例与 `loom-ui` 共享同一套 `FontAtlas` / `TextLayout` / `TextRenderer`；`samples/common/FreeTypeText.h` 只保留类型别名。
- `FontAtlas::load()` 是返回 `Expected<FontAtlas, TextError>` 的静态工厂；`FontAtlasOptions` 统一描述 sizes、sample text、render mode、ASCII 预加载、图集尺寸与 padding。
- `TextRenderer::create()` 是返回 `Expected<TextRenderer, TextError>` 的静态工厂；`TextRendererOptions` 描述 shader 目录 / 文件、最大顶点数与 sampler。`TextRenderer` 不持有 `FontAtlas` 指针，`update` / `updateBlocks` 显式接收 atlas 并返回 `Expected<TextUpdateStats, TextError>`。
- 普通文本使用 FreeType 位图字形；`text_sdf` 使用 `FT_RENDER_MODE_SDF`，由 shader 做阈值、轮廓和平滑。
- 不引入 `msdf-atlas-gen` 资产管线；MSDF 不作为后续计划。
- `Loom.h` / 核心库不包含文字 API；需要 FreeType 的目标链接 `loom::text`。

## 4. 后果

| 维度 | 影响 |
| --- | --- |
| 公开 API | `loom-text` 提供工厂 + `Expected` 错误模型；缺失字体 / 字号 / 字形 / atlas 满 / shader 缺失均可见 |
| 资产 | 不需要 MSDF JSON / PNG；字体来自 `data/fonts` 子模块 |
| 运行时 | 图集生成有启动成本；当前按字号预生成，尚未做 LRU / 动态扩容 |
| 限制 | 不做 shaping / bidi / 复杂脚本；MSDF 不在支持范围内 |

## 5. 后续

- 若 UI 需要按需字形、measure / wrap 或控件级批处理，在 `loom-text` 上增量扩展，并保持现有工厂 / `Expected` 契约。
