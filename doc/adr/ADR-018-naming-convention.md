# ADR-018：公共方法命名采用 camelCase

| 项 | 内容 |
| --- | --- |
| 状态 | Accepted（2026-10-31） |
| 决策 | 成员函数 / 自由函数使用 camelCase；类型 PascalCase；变量与数据成员 snake_case |
| 影响 | `doc/09-LOOM-CODING-STYLE.md`、`include/loom/Window.h`、`src/platform/WindowGlfw.cpp`、`samples/mouse_control`、`test/contract/WindowContract.h`、`03` / `04` / `07` / `08` 的 Window 引用 |

## 1. 背景

早期契约文档统一使用 snake_case 方法名（`is_open`、`poll_events`、`begin_frame`、`create_mesh`）。`Window` 的第一版实现沿用了这个风格，但项目决定方法名使用 camelCase，以区分“方法”和“数据字段”：

- 类型：`Window`、`WindowDesc`
- 方法：`isOpen()`、`pollEvents()`、`nativeHandle()`
- 数据字段：`WindowDesc::width`、`RenderItem::world_transform`

## 2. 决策

采用以下命名规则，并写入 `09-LOOM-CODING-STYLE.md`：

- 成员函数、自由函数：camelCase。
- 类型：PascalCase。
- 局部变量、参数：snake_case。
- 数据成员：snake_case + 尾随 `_`。
- 命名空间：小写。
- 枚举类型与枚举值：PascalCase。
- 宏：`LOOM_UPPER_SNAKE`。
- 文件名：PascalCase（C++ 源/头）；目录名 snake_case；`CMakeLists.txt`、第三方库、工具脚本例外。

## 3. 备选方案

| 方案 | 做法 | 否决理由 |
| --- | --- | --- |
| A（采纳） | 方法 camelCase，变量/字段 snake_case | 方法一目了然，数据契约保持现有字段名 |
| B | 全部 snake_case | 方法名与字段名难以区分；与项目选定的风格冲突 |
| C | 方法 PascalCase（Google 风格） | 与使用者偏好不符；构造调用与方法调用视觉上过于接近 |
| D | 全部 camelCase（含字段/参数） | 会破坏已有数据契约、shader ABI 与大量文档；收益不足以抵消迁移成本 |

## 4. 迁移

- `Window` 已迁移：`isOpen` / `pollEvents` / `nativeHandle`；文件改为 `Window.h` / `WindowGlfw.cpp`。
- 数据契约已迁移：`BoundingBox.h`、`MeshData.h`、`Camera.h`、`Mesh.h`、`Material.h`、`RenderItem.h`、`FrameContext.h`；`Material::setTexture` / `setUniform`。
- 资源所有权已迁移：`ResourceHandle.h`、`DeletionQueue.h`、`src/private/loom/internal/ResourceManager.h`、`include/loom/ExternalSemaphore.h`、`EscapeHatch.h`。
- `SyncPolicy` 在实现时冻结为 camelCase：`policy/SyncPolicy.h` 的 `createFrameSync` / `destroyFrameSync` / `submitAndSignal` / `waitForFrame` / `supportsTimeline` / `supportsExternalInjection`。
- `LifetimePolicy` 在实现时冻结为 camelCase：`policy/LifetimePolicy.h` 的 `acquire` / `retire` / `collectGarbage`。
- `CullPolicy` 在实现时冻结为 camelCase：`policy/CullPolicy.h` 的 `cull`；`FrameContext` 的 `timelineValue` / `swapchainImageIndex` / `frameIndex` / `elapsedTime` / `commandBuffer`。
- 其他契约（如 `begin_frame`、`create_mesh`、`set_camera`）在对应模块实现时，代码与契约文档**同一次提交**迁移。
- 新代码、示例、测试立即使用 camelCase。
- 迁移完成前，未迁移的方法在实现中必须与当前契约逐字一致。
- 本仓库尚未发布 1.0，没有 ABI 稳定性承诺，因此改名不涉及兼容层。

## 5. 影响面

| 维度 | 影响 |
| --- | --- |
| 公开 API | `Window::isOpen`、`Window::pollEvents`、`Window::nativeHandle` |
| 数据契约 | 不变：`WindowDesc::width`、`RenderItem::world_transform` 等仍为 snake_case |
| 文件 | C++ 源/头改为 PascalCase；目录名保持 snake_case |
| 文档 | 新增 `09-LOOM-CODING-STYLE.md`；`03` / `04` / `07` / `08` 的 Window 方法名同步 |
| 验收 | `window_contract` 覆盖重命名后的方法；构建与 CTest 通过 |

## 6. 与五条信念的对照

- **契约先于实现**：命名规则先写入编码规范，再让代码与文档对齐。
- **给选择，不给决定**：第三方库保持上游命名；Loom 在适配层做映射，不强迫外部库改名。
- **可调试性**：统一的方法命名让调用点、栈帧与文档检索保持一致。
