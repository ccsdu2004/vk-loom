# 11. Loom UI 模块设计（基于 uwe::ui 移植）

> 本文档定义 `loom-ui` 辅助库的设计、边界、移植策略与验收门槛。
>
> **UI 模型不重新设计。** 上游基线是 `F:\framework\uwe\ui`；本模块保留其 widget 树、布局、样式、焦点/弹层与交互语义，只把 SFML 宿主层替换为 Loom 的 Vulkan 渲染、输入与文本能力。
>
> 公开 API 的唯一来源是 `loom-ui/include/loom_ext/ui/` 下的头文件；本文档负责解释设计，不重复定义头文件。核心契约仍以 `07-LOOM-DATA-CONTRACTS.md` 为准；`loom-ui` 不向核心契约添加类型。库边界遵循 `10-LOOM-LIBRARY-STRUCTURE.md`。

## 0. 实施状态（2026-11-17）

- **P0 已完成**：`LOOM_BUILD_UI`、`loom-ui` target、`loom-ui/include/loom_ext/ui`、`loom-ui/src`、`LOOM_UI_API`；`UiTypes` / `UiEvent` / `UiPainter` / `UiFontKeys`；内部 `NumberTween` 与颜色工具。
- **P1 已完成**：`UIWidget`、`UILayout` / `UIBox` / `UIHBox` / `UIVBox` / `UIGridLayout` / `UIStackLayout` / `UIRelativeLayout` / `UIDock`、`UIUnit` / `SizePolicy`、`UIWidgetStyle` / `Background` / `UIColors` / `UISizes` / `WidgetOutline`、`UIManager` 的 roots / focus / popup / active / 布局刷新 / 事件路由。
- **P2 已完成（渲染后端）**：
  - `UiRenderTarget`：顶点合批、按纹理 + 裁剪分桶、`setScissor`、圆角矩形、变换栈。
  - `UiResourceRegistry`：纹理 key → `TextureHandle` + 像素尺寸；字体 key 预留。
  - `ui.vert` / `ui.frag` 由 `loom-ui` 构建时编译；`UiRenderTarget` 使用 `LOOM_UI_SHADER_DIR`。
  - `Background` 走 `UiPainter`，支持纯色、纹理、九宫格；每个纹理缓存独立 `Material`，避免录制期更新 descriptor。
  - `samples/ui_widgets` 已改用 `UiRenderTarget`；`sample_ui_widgets` smoke 通过，无 validation 错误。
  - `UIPicture` + `UIPictureStyle` 已移植；`UIManager::setResourceRegistry` 提供 texture key 解析；`ui_overlay` 的图标已改为 `UIPicture` 控件树。
  - `UiText`（FontAtlas 纹理、UTF-8、measure、字符换行、对齐、粗体/下划线/删除线）与 `UILabel` 已移植；`UIManager::setTextRenderer` 提供字体渲染器。
  - `ui_overlay` 的文字改为 `UILabel`；新增 `samples/ui_widgets`，演示 `UIVBox` + `UIHBox` + `UIGridLayout` + `UIPicture` + `UILabel`。
  - `UIPanel` + `UIPanelStyle`：标题栏、body/title 背景、边框、内容区、auto-fit、拖动/clamp。
  - UiInput::pollWindowEvents：把手窗口鼠标快照转成 UiEvent；ui_widgets 支持拖动面板。
  - UIButtonStyle / UITextButton / UiSignal：点击、右键、按下信号；按钮文字由 UiText 绘制。
- **仍待补齐的 P3/P4**：
  - `ui_overlay` 的面板仍直接调用 `UiRenderTarget`（未改成 `UIPanel`）。
  - Window::textInput() 暴露 GLFW char callback 的 UTF-32 码点（含 IME 提交）；UiInput 优先使用平台文本事件，UILineEdit 支持 Unicode 输入。
  - DPI/resize：`UiInput` 按 `Window::contentScale()` 将光标映射到 framebuffer 像素；`ui_overlay` 每帧读取最新尺寸。
  - `UIManager::showToast` 已接入 `UIToast`（淡入/停留/淡出）；错误/警告颜色已支持。
  - `UILayout::processEvent` 对普通容器不消费事件，面板在 P3 覆盖。
  - `UIManager` 对多数 `WidgetType` 使用基础 `UIWidgetStyle`；专属 style 随控件移植（Picture 已接入）。
  - stencil 圆角裁剪已接入 `UiRenderTarget::pushClipRounded`；无 stencil 时回退 scissor。
- **测试**：`ui_contract` 40 项通过；`sample_ui_overlay`、`sample_ui_widgets` 通过；关键 headless 示例接入 golden image。

------

## 1. 目标与非目标

### 1.1 目标

1. **复用上游成熟设计**：保持 `UIWidget` / `UILayout` / `UIManager` / `style/*` 的类名、职责与行为，降低移植后的认知成本。
2. **提供完整 UI 能力**：窗口面板、标签、按钮、图片、滑条、复选框、下拉框、列表、表格、标签页、树、滚动容器、Toast、弹层、焦点与键盘输入。
3. **与 Loom 渲染架构一致**：UI 通过 `CommandBuffer` 录制，可以放在 `RenderGraph` 的 pass 中；不引入 OpenGL、不依赖 SFML、不暴露 Vulkan 类型。
4. **共享文本能力**：文字复用 `loom-text`（FreeType），不在 UI 库内重复实现字体解析。
5. **可测试**：布局、命中测试、焦点、事件路由、绘制列表与文本测量都有契约测试；可选 golden image。
6. **可裁剪**：`LOOM_BUILD_UI=OFF` 时核心、`loom-text` 与其它辅助库仍可构建（`10` §11）。

### 1.2 非目标

1. **不重写控件模型**：不把 shared_ptr 树改成 ECS，不引入 CSS，不重新设计布局语言。
2. **不做编辑器框架**：不提供 docking 工作区、属性编辑器、节点图；`UIDock` 只保留上游的窗口停靠语义。
3. **不做无障碍/完整 IME**：首版不承诺屏幕阅读器、复杂输入法候选窗；IME 作为后续独立能力。
4. **不内置美术资源**：字体、皮肤、图标由使用方提供；模块只定义 key 与解析规则。
5. **不把 UI 放进核心**：`loom` 不感知 `loom-ui`；`Loom.h` 不聚合 UI；UI 有独立聚合头 `loom-ui/include/loom_ext/ui/Ui.h`。
6. **不保留 SFML 兼容层作为长期依赖**：允许 P0 用临时值类型兼容层减少移植 diff，但最终产物不得 include `<SFML/...>`。

------

## 2. 上游基线：uwe::ui

### 2.1 模块构成

| 层 | 上游位置 | 作用 |
| --- | --- | --- |
| Widget 基类 | `widgets/UIWidget.h/.cpp` | 树节点、几何、padding、状态机、z-order、hit-test、样式解析 |
| 布局 | `layout/*` | `UILayout` / `UIBox` / `HBox` / `VBox` / `UIStackLayout` / `UIGridLayout` / `UIRelativeLayout` / `UIDock` |
| 尺寸意图 | `widgets/UIUnit.h`、`SizePolicy.h` | Pixels / Percent / Flex / Natural |
| 控件 | `widgets/*` | 25+ 控件，含 `UIPanel`、`UIScrollableContainer`、`UIContextMenu`、`UIRichLabel` |
| 样式 | `style/*` | 每状态背景、文本色、描边、圆角、字体 key、XML 序列化 |
| 门面 | `UIManager` | roots、焦点、popup、toast、事件路由、布局刷新、绘制遍历 |
| 绘制 | 各控件 `draw()`、`Background`、`StencilClip` | 基于 `sf::RenderTarget` / `sf::Shape` / `sf::Text` |
| 事件 | `sf::Event` | 鼠标移动/按下/释放/滚轮、文本输入、按键 |
| 资源 | `uwe::render::ResourceManager` | 纹理 key、字体 key、TextureAtlas |

### 2.2 上游设计要点

- **树 + 布局分离**：`UIWidget` 只表达节点；`UILayout` 子类负责排列；面板、滚动列表都是容器。
- **尺寸意图显式化**：`SizePolicy` 区分 Natural / Fixed / FitParent / Flex / Percent；`UIUnit` 是底层单位。
- **状态驱动样式**：`State{Normal,Hover,Pressed,Disabled}` 对应不同 `Background` 与文本色；hover 缩放与颜色过渡是动画。
- **焦点与弹层是管理器职责**：`UIManager` 决定键盘事件只发给焦点控件，popup 捕获鼠标，Toast 在最高 z-order。
- **命中测试递归**：`hitTest()` 先子后自身，按 z-order 取最前；`widgetAt()` 从最高 z-order 根开始。
- **虚拟化**：`UIVirtualizationEngine` 只为可见行创建/复用子控件，列表/表格不随数据量线性膨胀。

### 2.3 上游硬依赖（移植时必须处理）

| 依赖 | 使用点 | 处理 |
| --- | --- | --- |
| SFML Graphics/Window/System | 绘制、事件、颜色、矩形、字符串、变换、stencil | 替换为 Loom 宿主层 |
| `uwe::render::ResourceManager` | 字体/纹理 key、`sf::Font` / `sf::Texture` | 替换为 `UiResourceRegistry` |
| `uwe::render::NumberTween` | hover/颜色过渡 | 移植为 `loom-ui` 内部小 tween |
| `uwe::render::RoundedRectangleShape` / `RoundedHexagonShape` | 圆角/多边形背景 | 用 `UiPainter` 生成几何或路径 |
| `uwe::render::TextureAtlas` | 九宫格/图集 region | 由 `UiTexture` 描述替代 |
| `uwe::data::NonCopyable` / `LogManager` / `XmlUtils` | 基类宏、日志、XML | 用 Loom 宏/日志；XML 需引入 `tinyxml2` |
| `uwe::core::LanguageManager` | `UILoc.h` | 不移植；文本由使用方本地化后传入 |
| `tinyxml2` | `UIStyleSerializer` | 首版可延后；若保留主题文件工作流则引入 |

------

## 3. 移植原则

1. **保留类名与命名空间层级**：`UIWidget`、`UILayout`、`UIManager`、`WidgetType` 等不改名；命名空间由 `uwe::ui` 变为 `loom::ui`。
2. **保留公开方法语义**：`setSize` / `setPosition` / `setPadding` / `setSizePolicy` / `hitTest` / `processEvent` / `draw` 的行为与上游一致。
3. **只替换宿主层**：
   - `sf::RenderTarget` → `UiPainter` + `UiRenderTarget`
   - `sf::Event` → `UiEvent`
   - `sf::Text` / `sf::Font` → `loom-text` 适配层
   - `sf::Texture` / ResourceManager key → `UiTexture` + `UiResourceRegistry`
   - `StencilClip` → 首版 scissor 裁剪；stencil 作为可选后端
4. **允许的最小偏差**必须登记在 §14，不静默改变控件行为。
5. **先纯逻辑、后渲染**：布局/样式/树先通过测试，再逐个控件接入绘制。

------

## 4. 总体架构

```text
应用 / 游戏逻辑
      │
      ▼
┌──────────────────────────────────────────────┐
│ loom-ui                                       │
│                                               │
│  UIManager                                    │
│    ├── roots: shared_ptr<UIWidget> 树          │
│    ├── focus / popup / toast                   │
│    ├── processEvent(UiEvent)                   │
│    └── draw(UiRenderTarget&)                   │
│                                               │
│  UIWidget / UILayout / UIBox / ...             │
│    ├── 几何、状态、z-order、hit-test            │
│    └── draw() → UiPainter 接口                 │
│                                               │
│  UiText                                       │
│    ├── 测量、换行、对齐、rich text              │
│    └── 字形绘制 → loom-text::FontAtlas          │
│                                               │
│  UiResourceRegistry                            │
│    └── key → TextureHandle / FontAtlas         │
└───────────────┬──────────────────────────────┘
                │ 只依赖 loom / loom-text
                ▼
┌──────────────────────────────────────────────┐
│ loom 核心                                     │
│  CommandBuffer / Material / Texture / Mesh    │
│  Renderer / RenderGraph / PassBuilder         │
│  Window（鼠标/键盘快照）                       │
└──────────────────────────────────────────────┘
```

**依赖规则**：

- `loom-ui` → `loom`、`loom-text`；可选 `loom-input` 只用于动作映射，不进入控件核心。
- `loom` 与 `loom-text` 不得 include `loom-ui`。
- `loom-ui` 不暴露 Vulkan / GLFW / SFML 类型。
- `loom-ui` 的公开头文件只 include `loom/` 与 `loom_ext/ui/`；实现可 include `loom-ui/src/` 内部头。

------

## 5. 文件布局与构建

```text
loom-ui/include/loom_ext/ui/
├── Ui.h                     # 聚合头（不进入 Loom.h）
├── Predef.h                 # 前置声明
├── UiExport.h               # LOOM_UI_API
├── UiTypes.h                # Vec2 / Rect / Color / Transform2D / String 等值类型
├── UiEvent.h                # 事件模型
├── UiPainter.h              # 绘制抽象
├── UiRenderTarget.h         # 绘制后端
├── UiResourceRegistry.h     # 纹理/字体 key 注册
├── UiText.h                 # 文本测量与绘制适配
├── widgets/
│   ├── UIWidget.h
│   ├── UIManager.h
│   ├── UILabel.h
│   ├── UIPanel.h
│   ├── UIPicture.h
│   ├── ...
├── layout/
│   ├── UILayout.h
│   ├── UIBox.h
│   ├── UIGridLayout.h
│   ├── ...
└── style/
    ├── UIWidgetStyle.h
    ├── Background.h
    ├── UIColors.h
    └── ...

loom-ui/src/
├── UiRenderTarget.cpp
├── UiResourceRegistry.cpp
├── UiText.cpp
├── UiBatch.cpp / UiBatch.h
├── Anim.cpp / Anim.h        # 内部 tween
├── layout/*.cpp
├── style/*.cpp
└── widgets/*.cpp
```

CMake：

```cmake
option(LOOM_BUILD_UI "Build loom-ui helper library" ON)

add_library(loom-ui ...)
target_link_libraries(loom-ui PUBLIC loom::loom loom::text)
target_compile_definitions(loom-ui PRIVATE LOOM_UI_EXPORTS)
```

- 动态库模式与其它辅助库一致，使用 `LOOM_UI_API`。
- 默认不启用 unity build；如移植期需要，可临时开启，稳定后关闭。
- `tinyxml2` 若引入，放在 `third_party/`，只由 `loom-ui` 私有链接。

------

## 6. 核心接口设计

### 6.1 值类型（`UiTypes.h`）

为减少上游代码 diff，保留与 SFML 相近的字段形态，但**不依赖 SFML**：

```cpp
namespace loom::ui {

using Vec2 = glm::vec2;          // 有 .x / .y，可直接替换 sf::Vector2f 的多数用法
using String = std::string;      // UTF-8

struct Rect {
    Vec2 position{0.0f};
    Vec2 size{0.0f};

    float left() const noexcept;
    float top() const noexcept;
    float right() const noexcept;
    float bottom() const noexcept;
    bool contains(Vec2 point) const noexcept;
    Rect intersect(const Rect& other) const noexcept;
};

struct Color {
    std::uint8_t r = 255, g = 255, b = 255, a = 255;

    static const Color White;
    glm::vec4 toFloat() const noexcept;   // sRGB 编码值，上传时按约定转换
};

struct Transform2D {
    // 2D 仿射：缩放/平移，供 hover scale 使用
    Vec2 scale_factor{1.0f};
    Vec2 translation{0.0f};

    void translate(const Vec2& offset) noexcept;
    void scale(const Vec2& factor) noexcept;
    Vec2 transformPoint(const Vec2& point) const noexcept;
};

}  // namespace loom::ui
```

**约定**：

- UI 坐标是 **framebuffer 像素**，原点左上，Y 向下；与 `Window::width()/height()` 一致。
- 颜色按 sRGB 解释；顶点上传时由 `UiRenderTarget` 转换为管线期望的编码。
- 字符串统一 UTF-8；解码复用 `loom::text::decodeUtf8`。

### 6.2 事件模型（`UiEvent.h`）

不直接使用 `sf::Event`，也不把 `Window` 指针传进控件：

```cpp
namespace loom::ui {

enum class MouseButton { Left, Right, Middle };

struct MouseMoveEvent   { Vec2 position; };
struct MouseButtonEvent { MouseButton button; Vec2 position; };
struct MouseWheelEvent  { Vec2 position; float delta; };
struct TextEnteredEvent { std::uint32_t codepoint; };
struct KeyEvent         { std::uint16_t key; bool pressed; bool repeat; };

using UiEvent = std::variant<
    MouseMoveEvent,
    MouseButtonEvent,   // pressed / released 由 UiEventKind 区分
    MouseWheelEvent,
    TextEnteredEvent,
    KeyEvent>;

}  // namespace loom::ui
```

实现上可用 `struct UiEvent { Kind kind; ... }` 减少 `std::variant` 模板膨胀；只要保持“控件不接触窗口/原生事件”即可。

### 6.3 绘制抽象（`UiPainter.h`）

`UIWidget::draw()` 不再接收 `sf::RenderTarget`，而是写入一个绘制列表：

```cpp
namespace loom::ui {

class UiPainter {
public:
    virtual ~UiPainter() = default;

    virtual Vec2 size() const noexcept;
    virtual void fillRect(const Rect& rect, Color color,
                          float cornerRadius = 0.0f);
    virtual void drawTexture(const Rect& rect, TextureHandle texture,
                             const Rect& uv, Color tint);
    virtual void pushClip(const Rect& rect);
    virtual void popClip();
    virtual void pushTransform(const Transform2D& transform);
    virtual void popTransform();
    virtual TextureHandle resolveTexture(std::string_view key,
                                         Vec2* size = nullptr) const;
};

}  // namespace loom::ui
```

- `fillRect` 的圆角由后端生成三角扇/网格，不要求核心提供 SDF 材质。
- 九宫格由 `Background` 拆成 9 个 `drawTexture` 调用；`UiRenderTarget` 只负责单个 quad。
- `pushClip` 首版映射到 `CommandBuffer::setScissor`；嵌套时取交集。
- `pushTransform` 只用于 hover 缩放等 2D 变换；后端在 CPU 顶点阶段应用。
- `drawText` 在文本适配层（P3）加入；P2 由使用方继续调用 `loom-text::TextRenderer`。

### 6.4 绘制后端（`UiRenderTarget.h`）

```cpp
namespace loom::ui {

class UiRenderTarget final : public UiPainter {
public:
    struct Stats {
        std::uint32_t draw_calls = 0;
        std::uint32_t vertices = 0;
        std::uint32_t clipped_draws = 0;
        std::uint32_t skipped_draws = 0;
    };

    explicit UiRenderTarget(Renderer& renderer,
                            std::string shader_dir = {});
    ~UiRenderTarget();

    bool valid() const noexcept;
    void begin(std::uint32_t width, std::uint32_t height);
    void end(CommandBuffer& command_buffer);

    Vec2 size() const noexcept override;
    const Stats& stats() const noexcept;
    UiResourceRegistry& textures() noexcept;

    // UiPainter 实现
    void fillRect(...) override;
    void drawTexture(...) override;
    void pushClip(const Rect&) override;
    void popClip() override;
    void pushTransform(const Transform2D&) override;
    void popTransform() override;
    TextureHandle resolveTexture(std::string_view, Vec2*) const override;
};

}  // namespace loom::ui
```

**批处理规则**：

- 按 `(clip 栈, texture, pipeline)` 分桶；同桶内的 quad 合批。
- 默认使用两个 pipeline：solid（顶点色）与 textured（纹理 + tint）。后续可合并为单 pipeline + 纹理数组。
- 文本与图片共用 textured pipeline；字形纹理与图片纹理不同则拆桶。
- 每个桶最多一次 `bindMaterial` + 一次 `bindVertexBuffer` + `drawIndexed`；目标是把 `ui_overlay` 级别的面板从 ~6 draw 降到 2–4。
- 顶点格式建议：`position: FLOAT2`、`uv: FLOAT2`、`color: UNORM8_4`；solid 使用白色 UV 或专用 pipeline。

### 6.5 文本适配（`UiText.h`）

`loom-text` 的 `FontAtlas` + `TextRenderer` 按“整块文本”上传，足以让 UI 适配层复用字形与布局，但不负责控件级批处理。`loom-text` 的公开入口统一为工厂 + `Expected`：

```cpp
namespace loom::text {

enum class TextErrorCode { /* FontFileNotFound, EmptySizes, InvalidSize, AtlasFull, ... */ };
struct TextError { TextErrorCode code; std::string message; };

struct FontAtlasOptions {
    std::vector<int> sizes{32};
    std::string      sample_text;
    GlyphRenderMode  render_mode = GlyphRenderMode::Bitmap;
    bool             preload_ascii = true;
    uint32_t         atlas_width = 2048;
    uint32_t         atlas_height = 2048;
    uint32_t         padding = 2;
};

static Expected<FontAtlas, TextError> FontAtlas::load(
    std::string path, const FontAtlasOptions& = {});

struct TextRendererOptions {
    std::string shader_dir;
    std::string vertex_shader = "text.vert.spv";
    std::string fragment_shader = "text.frag.spv";
    uint32_t    max_vertices = 65536;
    SamplerDesc sampler;
};

static Expected<TextRenderer, TextError> TextRenderer::create(
    Renderer&, const FontAtlas&, const TextRendererOptions& = {});

Expected<TextUpdateStats, TextError> TextRenderer::update(
    Renderer&, const FontAtlas&, std::span<const TextLine>,
    uint32_t width, uint32_t height,
    const TextLayoutOptions& = {});

}  // namespace loom::text
```

`TextLayoutResult` 保存本次布局使用的 `TextLayoutOptions`，并报告 `missing_glyphs` / `unknown_sizes` / `invalid_utf8`；`TextMeshBuilder::build` 只读取该结果，不再接收第二份 options。`x` 对 Left / Center / Right 都是偏移量；`TextVerticalAlign::Top/Center/Bottom` 决定 `y` 的锚定语义。

使用方优先使用高层 `TextPainter`，不需要直接拼 `TextLine` / `TextBlock`：

```cpp
auto font = loom::text::Font::load("fonts/Inter.ttf", {.sizes = {24, 32}});
auto text = loom::text::TextPainter::create(renderer, *font);
text->begin(width, height);
text->draw({.text = "Hello",
            .size = 32,
            .position = {40.0f, 30.0f},
            .color = glm::vec4(1.0f),
            .style = {.bold = true}});
text->end(renderer);
text->render(command_buffer);
```

UI 侧适配层设计如下：

```cpp
namespace loom::ui {

struct TextMetrics {
    float width = 0.0f;
    float height = 0.0f;
    float line_height = 0.0f;
    float baseline = 0.0f;
};

struct TextRunStyle {
    int size = 16;
    Color color;
    bool bold = false;
    bool italic = false;
    bool underline = false;
    bool strikethrough = false;
};

struct TextDrawCommand {
    std::string text;          // UTF-8
    Rect rect;                 // 布局区域
    TextRunStyle style;
    TextAlign align = TextAlign::Left;
    TextWrap wrap = TextWrap::None;
    bool ellipsis = false;
};

class UiText {
public:
    static TextMetrics measure(const FontAtlas& atlas,
                               std::string_view text,
                               const TextRunStyle& style,
                               float max_width = 0.0f);
    static std::vector<TextDrawCommand> layout(...);
};

}  // namespace loom::ui
```

**对 `loom-text` 的要求（按优先级）**：

1. `FontAtlas` 支持**按需添加字形**（运行期出现新字符时不失败）。
2. 提供 `measure`（宽/高/行高/基线）与 `wrap`（按宽度换行）。
3. 提供字形级绘制或可复用的 `TextVertex` 生成，避免每个控件单独创建 `TextRenderer` 与纹理上传。
4. `UIRichLabel` / `RichText` 需要多 style run；首版可只支持整段单 style，rich text 后置。

> 文本是移植的最大技术风险。没有 `measure + wrap + 按需字形`，`UILabel`、`UIPanel` 标题、`UILineEdit` 都无法无损移植。P1/P2 可先用固定 ASCII 与单行文本验证布局，P3 必须补齐。

### 6.6 资源注册（`UiResourceRegistry.h`）

```cpp
namespace loom::ui {

class UiResourceRegistry {
public:
    struct TextureInfo {
        TextureHandle handle;
        Vec2 size{0.0f, 0.0f};
    };

    void registerTexture(std::string_view key, TextureHandle texture,
                         Vec2 size = {0.0f, 0.0f});
    void unregisterTexture(std::string_view key);
    bool hasTexture(std::string_view key) const;
    TextureHandle texture(std::string_view key,
                          Vec2* size = nullptr) const;

    void registerFont(std::string_view key, const text::FontAtlas* atlas);
    void unregisterFont(std::string_view key);
    const text::FontAtlas* font(std::string_view key) const;
    void clear();
};

}  // namespace loom::ui
```

- key 规则沿用上游：`"atlas/region"`、`"icon_attack"`，空 key 表示无纹理。
- 注册表持有 `TextureOwner` 或弱引用；使用方也可只注册视图，生命周期由使用方保证（契约与 `ResourceView` 一致）。
- 字体使用 `FontAtlas` 的稳定地址；注册表不复制 atlas。

------

## 7. 渲染设计

### 7.1 渲染顺序

1. `UIManager::draw` 按 z-order 升序遍历 roots。
2. 每个 `UIWidget::draw` 先画自身背景，再画子树（布局基类负责遍历子节点）。
3. 同一 z-order 保持插入顺序；`bringToFront` 调整插入顺序。
4. 所有 draw 命令进入 `UiRenderTarget` 的绘制列表，`end()` 时统一提交。

### 7.2 裁剪

- 首版：**scissor clip**。`pushClip` 入栈并与当前 clip 求交，`CommandBuffer::setScissor` 在每次 draw 前设置。
- `UIPanel` 的内容区、`UIScrollableContainer` 的可见区都映射为 `pushClip/popClip`。
- 圆角裁剪、非矩形裁剪、stencil 嵌套：首版不支持；`UIScrollableContainer` 使用矩形 scissor 即可覆盖列表/表格场景。
- 后续如需要 stencil，需在核心暴露 pipeline 的 stencil 状态与 depth-stencil 附件；该改动走 ADR，不在 UI 模块内私接 Vulkan。

### 7.3 变换与悬停缩放

- `getHoverTransform` 的 2D 仿射在 `UiPainter::pushTransform` 中表达，后端对顶点应用。
- 不为每个 widget 创建 material；变换是 CPU 顶点处理。

### 7.4 混合与深度

- UI 统一 `BlendMode::AlphaBlend`、`CullMode::None`、`depth_test=false`、`depth_write=false`。
- 由于 UI 按顺序绘制，不使用深度测试；z-order 由绘制顺序决定。
- 颜色空间：默认把 `Color` 视为 sRGB。若 swapchain 为 sRGB，后端保持线性化约定一致；详细规则在 `UiRenderTarget` 实现时固定并写测试。

### 7.5 与 RenderGraph 集成

```cpp
renderer.graph().addPass("ui", [&](loom::PassBuilder& p) {
    p.writeSwapchain();
    p.setCallback([&](loom::CommandBuffer& cb, const loom::FrameParams&) {
        ui.draw(cb);   // UIManager::draw(UiRenderTarget&) + end(cb)
    });
});
```

- 只做 UI 覆盖时：`ui` pass 直接写 swapchain，可先 clear。
- 在场景上叠加时：场景 pass 写离屏 `TextureHandle`，UI pass 读取该纹理并写 swapchain；UI 的背景层绘制一个全屏纹理 quad 完成合成。
- 真正的“保留场景内容”的 load-op 叠加依赖核心 `beginPass` load op 能力（见 `TODO.md` §7 待处理项）。在核心支持前，使用离屏合成路径。

### 7.6 尺寸与 DPI

- `UIManager::draw` 使用 `UiRenderTarget` 的 framebuffer 尺寸；尺寸变化时触发 `applyLayout`。
- 首版坐标单位为物理像素；若需要逻辑坐标，使用方在输入与布局前乘/除 DPI scale。
- 不把 DPI scale 放进 widget 内部，保持与上游一致的“像素输入”语义。

------

## 8. 输入、焦点与弹层

### 8.1 事件来源

- 鼠标：`Window::mouseState()`（位置、delta、scroll、按键快照）。
- 键盘：`Window::keyState(Key)`。
- 文本：当前 `Window` 没有字符输入/IME；`UILineEdit`、`UIComboBox` 的文本输入需要新增能力。
  - 选项 A：`Window` 增加 `textEntered()` 缓冲或回调（核心契约变更，走 ADR 并回写 `07`）。
  - 选项 B：`loom-input` 增加文本输入事件队列，`loom-ui` 依赖它。
  - 首版可先实现无文本输入控件，文本输入作为 P4 的显式阻塞项。

### 8.2 事件路由

与上游一致：

1. popup 打开时，鼠标事件只给 popup；外部左键按下关闭 popup 并丢弃。
2. 左键按下先解析焦点（可聚焦控件获得焦点，否则清除）。
3. 键盘/文本事件只发给焦点控件。
4. 鼠标事件按 roots 的 z-order 降序路由；控件返回 `true` 表示消费。
5. `MouseMove` 不消费，兄弟控件都需要它更新 hover。

### 8.3 控件状态机

保留 `UIWidget::State` 与 `processEvent` 的 press/release 语义：

- `MouseMove`：Normal→Hover，Hover→Normal，Pressed 移出时回 Normal。
- 左键按下在内部：Hover→Pressed，可聚焦控件请求焦点。
- 左键释放：Pressed→Hover/Normal；`releasedInside` 判定点击。
- Disabled 不响应交互。

### 8.4 焦点与 popup 的互相约束

- `setFocus` 与 `setPopup` 由 `UIManager` 独占；控件不直接修改。
- `closePopup` 时清除 `activeWidget` 与相关焦点。
- `UIManager` 析构时调用 `handleManagerDestroyed()`，让持有 manager 句柄的控件丢弃引用（沿用上游）。

------

## 9. 样式与主题

### 9.1 保留的样式模型

- `UIWidgetStyle`：每状态 `Background`（normal/hover/pressed/disabled）、`outline`、`hoverScale`、`textColor`、`fontKey`。
- 控件专属 style：`UIPanelStyle`、`UIButtonStyle`、`UISliderStyle`、`UITableStyle` 等。
- `UIManager::setWidgetStyle(WidgetType, unique_ptr<UIWidgetStyle>)` 注入默认样式；`UIWidget::setStyle` 覆盖单控件。
- `styleAs<T>()` 使用 `dynamic_cast` 语义，保持上游“跨类型返回 nullptr”的行为。

### 9.2 XML 序列化

- 上游用 `tinyxml2` + `UIStyleSerializer` 保存/加载主题。
- 首版（P1–P3）**可以只保留内存样式**，不阻塞控件移植。
- 若需要主题文件工作流，在 P5 引入 `tinyxml2` 到 `third_party/`，只由 `loom-ui` 私有链接；公开头文件只前向声明 `tinyxml2::XMLElement`。
- 不把 `.xml` 主题格式视为核心契约；它是 UI 模块的辅助能力。

### 9.3 颜色与字体 key

- `Color` 替代 `sf::Color`；`Background` 的 `color()` 返回本地 `Color`。
- `fontKey` 映射到 `UiResourceRegistry` 的字体表；空 key 使用模块默认字体（由使用方注册，不在库内内置字体文件）。
- 纹理背景使用 `"atlas/region"` key；九宫格 `middle` 矩形沿用上游字段。

------

## 10. 生命周期、所有权与线程

### 10.1 Widget 所有权

- 沿用上游：控件通过 `std::make_shared` 创建；容器以 `shared_ptr` 持有子节点；`UIManager` 以 `shared_ptr` 持有 roots。
- `UIWidget` 继承 `enable_shared_from_this`，不可移动、不可拷贝。
- `removeWidget` / `removeChild` 返回 `shared_ptr`，最后一个引用释放时销毁。
- `UIManager` 不拥有外部传入的 `UIWidget*`（如 `focusedWidget_`、`activeWidget_` 用 weak/裸观察指针）。

### 10.2 渲染资源所有权

- `UiResourceRegistry` 可持有 `TextureOwner`；也可只保存 `TextureHandle` 视图。
- 图内纹理（例如场景合成纹理）由 `RenderGraph` 拥有；UI 只读取其 `TextureHandle`，生命周期到 `clear()`/Renderer 销毁。
- `UiRenderTarget` 的顶点/索引缓冲由 `Renderer` 创建，按帧增长；不跨帧持有旧的提交状态。

### 10.3 线程

- 首版要求 **UI 树更新、事件处理、绘制录制在同一线程**（通常是渲染线程）。
- `loom-ui` 内部不加锁；与上游一致，控件不是线程安全的。
- 如未来需要后台构建 UI，使用方在后台构建好 `shared_ptr` 树后，在主线程 `addWidget`；不在后台调用 `draw/processEvent`。

------

## 11. 与上游的差异清单

以下偏差是**有意**的，必须保持可见：

| 项 | 上游 | Loom 移植 | 原因 |
| --- | --- | --- | --- |
| 渲染后端 | `sf::RenderTarget` | `UiPainter` + `UiRenderTarget` | Loom 是 Vulkan，不能混用 SFML OpenGL |
| 事件 | `sf::Event` | `UiEvent` | 脱离 SFML；与 `Window` 快照解耦 |
| 文本 | `sf::Font` / `sf::Text` | `loom-text` + `UiText` | 复用 FreeType 文本层 |
| 纹理 | `ResourceManager` key → `sf::Texture` | `UiResourceRegistry` → `TextureHandle` | 使用 Loom 资源层 |
| 裁剪 | SFML Stencil + GL viewport | scissor 首版；stencil 后置 | 核心 stencil 状态未公开 |
| 动画 | `uwe::render::NumberTween` | `loom-ui/src/Anim.h` 内部 tween | 去掉 uwe::render 依赖 |
| XML 主题 | `tinyxml2` | 可选 P5 | 先保证控件可用 |
| 本地化 | `LanguageManager` + `UILoc` | 使用方传入本地化字符串 | 核心不引入语言管理器 |
| 日志 | `LogManager` | Loom 日志/错误回调 | 保持辅助库独立 |
| 命名空间 | `uwe::ui` | `loom::ui` | 模块归属 |
| 类名前缀 | `UI*` | 保持不变 | 降低移植 diff，不重新设计 |

------

## 12. 分阶段实施

### P0：骨架与值类型

交付：

- `LOOM_BUILD_UI`、`loom-ui` target、`loom-ui/include/loom_ext/ui`、`loom-ui/src`。
- `UiExport.h`、`Predef.h`、`UiTypes.h`（Vec2/Rect/Color/Transform2D/String）。
- 移除 `uwe/Namespaces.h`、`NonCopyable`、SFML 头的最小兼容层。
- 验收：`loom-ui` 空库可构建；`rg "SFML|sf::|uwe::" loom-ui/include/loom_ext/ui loom-ui/src` 为 0（临时兼容宏除外）。

### P1：树、布局与样式（无渲染）

移植：

- `UIWidget`、`UILayout`、`UIBox`、`UIHBox`、`UIVBox`、`UIStackLayout`、`UIGridLayout`、`UIRelativeLayout`、`UIDock`。
- `UIUnit`、`SizePolicy`、`UIWidgetStyle`、`Background`、`UIColors`、`UISizes`、`LayoutInfo`。
- `UIManager` 的 roots、焦点、popup、toast 管理（绘制先留空）。

验收：

- `UiLayoutContract`：Natural/Fixed/Percent/Flex 的尺寸计算、padding/margin、嵌套布局。
- `UiWidgetContract`：hit-test、z-order、状态机、可见/禁用。
- 无渲染依赖即可通过测试。

### P2：绘制后端与首批控件

交付：

- `UiPainter`、`UiRenderTarget`、批处理、scissor、tint、九宫格。
- `UIPanel`、`UILabel`（单行/固定 ASCII）、`UIPicture`、`UITextButton`、`UIProgressBar`。
- `ui_overlay` 改用 `loom-ui`，删除示例里的手写 quad/材质/网格。

验收：

- 示例无 validation 错误；`ui_overlay --frames 1` 通过。
- `UiRenderTarget::Stats` 显示面板元素合批后 draw call 明显下降。
- 文本测量使用 `loom-text`，不出现 SFML。

### P3：完整控件与文本

交付：

- `UIButton` / `UICheckBox` / `UIRadioButton` / `UISlider` / `UIScrollBar` / `UISegmentedControl` / `UIComboBox`。
- `UIScrollableContainer`、`UIListWidget`、`UITableWidget`、`UITreeWidget`、`UITabWidget`、`UIVirtualizationEngine`。
- `loom-text` 补齐测量/换行/按需字形；`UILabel` 支持换行与 ellipsis；`RichText` 首版支持单 style。
- `UILineEdit` 的显示与光标（文本输入事件在 P4）。

验收：

- `UiTextContract`：measure/wrap/alignment/ellipsis。
- `UiScrollContract`：虚拟化行数、裁剪后的命中测试。
- 列表/表格在 1000 行数据下只创建可见行控件。

### P4：输入、焦点与编辑

交付：

- `UiEvent` 适配：`Window` 鼠标/键盘 → `UIManager::processEvent`。
- 焦点、popup、toast、拖拽面板、滚轮滚动。
- 文本输入：`UILineEdit`、`ComboBox` 的字符输入、删除、光标移动。
- 若需要新增 `Window` 文本事件，完成 ADR + `07` 回写。

验收：

- `UiEventContract`：点击/悬停/焦点/弹层外点击关闭。
- `UILineEdit` 可用键盘输入；无焦点时按键不进入控件。
- `ui_overlay` 增加可交互按钮/滑条/输入框（或新增 `ui_gallery` 示例）。

### P5：主题、裁剪与打磨

交付：

- `tinyxml2` 主题文件读写（可选）；至少保留内存主题 API。
- stencil 圆角/嵌套裁剪（若核心能力就绪）。
- DPI 缩放、窗口 resize、最小尺寸策略。
- golden image 测试与性能基准。

验收：

- 主题文件 round-trip 测试。
- resize 后布局与命中测试一致。
- `ui_overlay` / `ui_gallery` 的 golden image 稳定。

------

## 13. 测试与验收

### 13.1 契约测试

| 测试 | 覆盖 |
| --- | --- |
| `UiLayoutContract` | 尺寸意图、padding/margin、嵌套布局、Dock |
| `UiWidgetContract` | hit-test、z-order、visible/enabled、状态机 |
| `UiEventContract` | 鼠标路由、焦点、popup、toast |
| `UiRenderContract` | draw list 顺序、scissor 交集、批次数、tint/九宫格 |
| `UiTextContract` | UTF-8、measure、wrap、align、ellipsis |
| `UiScrollContract` | 虚拟化、裁剪命中、滚动条同步 |
| `UiStyleContract` | 样式注入、styleAs、状态颜色（XML 可选） |

### 13.2 集成测试

- `ui_overlay`：面板 + 图片 + 文字 + 按钮，`--frames 1` 无 validation 错误。
- `ui_gallery`（P3/P4 新增）：覆盖主要控件与交互。
- `headless_offscreen` + UI：离屏渲染 UI 并读回像素，验证空/非空、关键颜色。
- golden image（P5）：固定尺寸、固定字体、固定状态，比较像素哈希。

### 13.3 构建与静态检查

- `LOOM_BUILD_UI=OFF` 时其余目标可构建。
- `loom-ui` 公开头文件不出现 `SFML`、`sf::`、`vulkan`、`GLFW`。
- `loom` 不 include `loom_ext/ui`。
- `doc_check` 通过；新增 ADR 时索引与 `07` §14 同步。

------

## 14. 风险与未决项

| 风险 | 影响 | 缓解 |
| --- | --- | --- |
| `loom-text` 能力不足 | UILabel/RichText/LineEdit 无法移植 | P3 前补齐 measure/wrap/按需字形；先单行 ASCII，再扩展 |
| 无字符输入/IME | LineEdit/ComboBox 不可用 | P4 增加 `Window` 文本事件或 `loom-input` 文本队列；走 ADR |
| stencil 未公开 | 圆角/复杂嵌套裁剪受限 | 首版 scissor；stencil 后置 |
| 上游隐藏依赖多 | 移植时编译失败/行为漂移 | §2.3 清单逐项替换；按 P0–P5 顺序 |
| `sf::String` 语义 | 多语言/UTF-32 差异 | 统一 UTF-8 + `decodeUtf8`；不提供 UTF-32 API |
| 样式 XML 依赖 `tinyxml2` | 主题工作流缺失 | P5 引入；P1–P3 用内存样式 |
| 每帧重建控件/顶点 | CPU 开销 | 保留虚拟化、布局脏标记、绘制列表合批；按帧统计 |
| 与 `RenderGraph` 叠加 | 无法直接 load-op 叠加场景 | 离屏场景 + UI 合成；核心 load-op 后置 |

**未决决策（实施前需拍板并登记 ADR）**：

1. **文本扩展归属**：扩展 `loom-text` 的测量/字形接口，还是在 `loom-ui` 内实现 `UiText` 适配层？建议扩展 `loom-text` 的测量与按需字形，UI 只做布局与绘制命令。
2. **文本输入 API**：修改 `Window` 增加文本事件，还是由 `loom-input` 提供？涉及核心契约时走 ADR。
3. **首版裁剪**：只做 scissor，还是同时补 stencil？建议 scissor 先行。
4. **主题 XML**：是否保留上游 XML 工作流？保留则 P5 引入 `tinyxml2`。
5. **命名**：是否保留 `UI*` 前缀？建议保留（不重新设计）。
6. **UI pass 合成**：首版用离屏场景 + UI 合成，还是等待核心 load-op？建议先离屏合成。

------

## 15. 迁移与兼容

- `samples/ui_widgets` 是第一个迁移目标：删除示例内的 `toNdc`、quad 生成、逐元素材质/网格，改为 `UIManager` + 控件。
- `samples/common/SampleHud.h` 保留为示例级 HUD，但不作为 `loom-ui` 的一部分；P2 后可改为基于 `UILabel`/`UIPanel` 的薄封装。
- `samples/common/FreeTypeText.h` 继续作为 `loom-text` 的别名头；`loom-ui` 不依赖它。
- 不要求其它示例立即迁移；`LOOM_BUILD_UI=OFF` 时它们不受影响。

------

## 16. 文档同步

实施时同步更新：

- `10-LOOM-LIBRARY-STRUCTURE.md`：`loom-ui` 状态由“规划”改为“已存在（首个切片）”，补 `LOOM_BUILD_UI` 与依赖。
- `TODO.md`：新增 UI 模块任务与文本/输入阻塞项。
- `samples/README.md`：`ui_overlay` 改为 `loom-ui` 驱动；新增 `ui_gallery`（如有）。
- `adr/`：文本输入 API、stencil、load-op 合成等涉及公开契约的决策。
- `07-LOOM-DATA-CONTRACTS.md`：仅当修改 `Window` / 核心能力时回写；`loom-ui` 自身类型不进入核心契约。

------

## 17. 一句话总结

**`loom-ui` 不是新的 UI 框架，而是 `uwe::ui` 在 Loom Vulkan 宿主上的移植**：保留 widget 树、布局、样式与交互语义，只替换渲染、事件、文本与资源四个宿主层。风险集中在文本测量与字符输入；只要这两项先行打通，其余控件可以按上游结构逐步、可测试地迁移。
