# ADR-024：文字渲染采用 FreeType 运行时字形图集

| 状态 | Accepted（2026-11-15） |
| --- | --- |
| 决策 | 示例与共享文本工具使用 FreeType 运行时字形图集；普通位图 + `FT_RENDER_MODE_SDF`；不采用 MSDF 离线管线 |
| 影响 | `samples/common/FreeTypeText.h`、`samples/freetype_text` / `text_sdf` / `text_layout` / `ui_overlay` / `text_3d`、`TODO` §6.2 |

## 1. 背景

Loom 的示例需要英文 / 中文混排、任意字体、不同字号、颜色、粗体 / 斜体 / 下划线 / 删除线，以及 SDF 轮廓。当前没有核心文本 API，文本能力放在 `samples/common/FreeTypeText.h`，由 FreeType 在运行时生成字形图集。

离线 `msdf-atlas-gen` 路线（MSDF JSON + PNG）曾作为备选，但它需要外部工具、固定字形集和新的资产导入路径；Loom 不采用该方案，也不为其保留 TODO 或公开接口。

## 2. 备选方案

| 方案 | 结论 |
| --- | --- |
| **A（采纳）FreeType 运行时图集** | 支持任意字体与中文，零离线资产；启动时需要生成图集 |
| B 离线 MSDF 管线 | 不采用：需要 `msdf-atlas-gen`、JSON importer、固定字形集，与运行时任意字体目标冲突 |
| C stb_truetype | 依赖小，但字形 / 中文 / SDF 能力弱于 FreeType |
| D 立即拆核心 `loom::text` 模块 | 当前只有示例消费，过早固化 API |

## 3. 决策

- 文字能力继续放在 `samples/common/FreeTypeText.h`，示例共享同一套 `FontAtlas` / `TextRenderer`。
- 普通文本使用 FreeType 位图字形；`text_sdf` 使用 `FT_RENDER_MODE_SDF`，由 shader 做阈值、轮廓和平滑。
- 不引入 `msdf-atlas-gen` 资产管线，也不新增核心文本目标；MSDF 不作为后续计划。
- `Loom.h` / 核心库不包含文字 API；示例需要 FreeType 时显式链接 `loom::freetype`。

## 4. 后果

| 维度 | 影响 |
| --- | --- |
| 公开 API | 无新增核心文本类型 |
| 资产 | 不需要 MSDF JSON / PNG；字体来自 `data/fonts` 子模块 |
| 运行时 | 图集生成有启动成本；当前按字号预生成，尚未做 LRU / 动态扩容 |
| 限制 | 不做 shaping / bidi / 复杂脚本；MSDF 不在支持范围内 |

## 5. 后续

- 若多个项目复用文本能力，再把 `FreeTypeText` 抽到 `loom::text`，并按 ADR 重新评审 API。
