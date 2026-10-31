# ADR-019：Pimpl 的使用范围

| 项 | 内容 |
| --- | --- |
| 状态 | Accepted（2026-10-31） |
| 决策 | 长期门面/资源类使用 `std::unique_ptr<Impl>`；值语义类型与每帧上下文不使用 owning pimpl |
| 影响 | `doc/09-LOOM-CODING-STYLE.md`、`include/loom/window.h`、`src/platform/window_glfw.cpp` |

## 1. 背景

`Window` 的第一版实现用 `void* handle_` + `width_` / `height_` 隐藏 GLFW，属于“半个 pimpl”：

- 公开头文件虽然不包含 GLFW，但 `Window` 的私有状态仍暴露在头文件里；
- `Window` 移动时对象地址变化，必须在 move 构造/赋值里重新 `glfwSetWindowUserPointer`，否则回调会指向旧对象；
- 其他长期类（`Renderer`、`RenderGraph`、`Material` 等）也需要隐藏 Vulkan / 后端实现。

## 2. 决策

对长期存在的门面类和资源所有者使用完整 pimpl：

```cpp
class Window {
public:
    // ...
private:
    struct Impl;
    explicit Window(std::unique_ptr<Impl> impl) noexcept;
    std::unique_ptr<Impl> impl_;
};
```

`Impl` 定义在 `src/`，保存 `GLFWwindow*` / 宽高 / 回调所需的稳定地址。析构、移动构造、移动赋值在 cpp 中 `= default`。

**使用 pimpl：**

- `Window`、`Renderer`、`RenderGraph`
- `Material`、`Mesh`、`Texture`、`Buffer`
- `DeletionQueue`（若保持公开类）

**不使用 pimpl：**

- 值语义 / 数据契约：`WindowDesc`、`RenderItem`、`MaterialDesc`、`FrameParams`、`BoundingBox`、`MeshData`、`Expected`、`Error`、`SubmitContext`。
- 每帧上下文：`FrameContext`、`CommandBuffer`、`PassBuilder`。它们使用非拥有的 `Impl*` / 句柄指向帧内状态，避免每帧堆分配。
- `Camera`：使用者状态，不是框架资源。

## 3. 备选方案

| 方案 | 做法 | 否决理由 |
| --- | --- | --- |
| A（采纳） | 长期类用 pimpl；值类型/热路径不用 | 隐藏实现、稳定地址；代价只落在长期对象上 |
| B | 所有类都用 pimpl | 数据契约失去值语义，`memcpy` / 聚合初始化失效；每帧上下文多一次分配 |
| C | 不用 pimpl，公开头文件声明 `*Impl` | 违反 R3；实现细节泄漏到公开头文件 |
| D | 用虚接口（`IWindow` / `IRenderer`）替代 | 门面不需要运行时多态，增加 vtable 与样板；策略类才需要纯虚接口 |

## 4. 契约

- 公开头文件只包含 `struct Impl;` 与 `std::unique_ptr<Impl>`；不包含 GLFW / Vulkan / VMA 头文件。
- `Impl` 定义在 `src/`，可包含平台/后端类型。
- `Impl` 的地址在门面对象移动时保持不变；回调、`user pointer`、延迟删除队列持有 `Impl*`，不持有门面对象地址。
- 门面析构、移动构造、移动赋值必须在 cpp 中定义（`Impl` 在头文件不完整）。
- 不使用 owning pimpl 的类型必须保持值语义、可拷贝、无额外堆分配。
- 每帧上下文可以用非拥有指针，但不得拥有 `Impl` 的生命周期。

## 5. 影响面

| 维度 | 影响 |
| --- | --- |
| 公开 API | 无变化；`Window` 的方法签名不变 |
| 公开头文件 | `window.h` 移除 `void* handle_` / 宽高字段，改为 `std::unique_ptr<Impl>` |
| 实现 | `window_glfw.cpp` 新增 `Window::Impl`；move 不再需要重绑 GLFW user pointer |
| 性能 | 每个 `Window` 一次堆分配 + 一次间接访问；窗口生命周期长，可忽略 |
| 验收 | `window_contract`、`loom_window`、构建与 CTest |

## 6. 与五条信念的对照

- **契约先于实现**：公开头文件只暴露契约，`Impl` 留在实现层。
- **可调试性是架构的一部分**：`Impl` 地址稳定，回调和延迟删除不会因门面移动而悬空。
- **给选择，不给决定**：门面用 pimpl，策略仍用纯虚接口；不为每个类强加同一种机制。
