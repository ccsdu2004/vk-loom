# 09. Loom 编码规范

> 本文档定义 Loom 源码的命名、格式与接口约束。契约文档（`07-LOOM-DATA-CONTRACTS.md`）定义“公开 API 是什么”，本文档定义“代码怎么写”。两者冲突时，以契约文档为准，并先修正契约。
>
> 命名决策记录在 `adr/ADR-018-naming-convention.md`。

------

## 1. 命名

| 类别 | 规则 | 示例 |
| --- | --- | --- |
| 类型 / 概念 | PascalCase | `Window`、`WindowDesc`、`RenderItem`、`MaterialDesc` |
| 公共 / 私有成员函数 | camelCase | `isOpen`、`pollEvents`、`nativeHandle`、`beginFrame` |
| 自由函数 | camelCase | `transformBounds`、`fromPositions`、`exportJson` |
| 局部变量 / 参数 | snake_case | `frame_index`、`world_transform`、`override_material` |
| 数据成员 | snake_case + 尾随 `_` | `handle_`、`width_`、`has_error_` |
| 全局变量 | `g_` + snake_case（尽量避免） | `g_window_count`、`g_glfw_mutex` |
| 命名空间 | 小写，可嵌套 | `loom`、`loom::builtin::meshes` |
| 枚举类型 | PascalCase | `Error::Code`、`DepthFormat` |
| 枚举值 | PascalCase | `D32`、`RGBA8_SRGB`、`PlatformInitFailed` |
| 编译期常量 | `k` + PascalCase | `kMaxFramesInFlight` |
| 宏 | `LOOM_` + UPPER_SNAKE | 项目宏使用 `LOOM_` 前缀；测试直接使用 GoogleTest 的 `TEST` / `ASSERT_*` |
| 文件名 | PascalCase（C++ 源/头） | `Window.h`、`WindowGlfw.cpp`、`BoundingBox.h`、`WindowContract.h` |
| 测试用例 | PascalCase | `WindowMovePreservesHandle` |
| ADR / 文档 | `ADR-NNN-*.md` / `NN-LOOM-*.md` | `ADR-018-naming-convention.md` |

**目录名保持 snake_case**（`src/platform`、`test/contract`、`samples/loom_window`）；`CMakeLists.txt`、第三方库与工具脚本（如 `tools/doc_check/doc_check.py`）保持原名。

**方法名不使用 snake_case。** `is_open`、`poll_events`、`native_handle` 是错误写法；对应写法是 `isOpen`、`pollEvents`、`nativeHandle`。数据字段仍使用 snake_case：`WindowDesc::width`、`RenderItem::world_transform`。

**缩写按单词处理。** `exportJson` 而不是 `exportJSON`，`resourceId` 而不是 `resourceID`，`supportsGpu` 而不是 `supportsGPU`。类型名中的缩写按 PascalCase 保留：`GpuDrivenSubmitPolicy`。

**第三方代码保持上游命名。** 例如 GLFW 的 `glfwCreateWindow` / `glfwPollEvents` 不改名；在 Loom 适配层边界映射到 camelCase。

------

## 2. 格式

- 4 个空格缩进，不使用 tab。
- 左花括号不换行（K&R）；函数、类、`if` / `for` / `while` 一致。
- 每个头文件使用 `#pragma once`。
- 指针/引用贴近类型：`T*`、`T&`。
- `const` 在参数类型后、`noexcept` 在 `const` 后：`bool isOpen() const noexcept;`。
- 命名空间结尾写 `}  // namespace loom`。
- include 顺序：本模块头文件 → C++ 标准库 → 第三方库 → 项目其他头文件；组间空一行。

```cpp
#include <loom/Window.h>

#include <memory>

namespace loom {

class Window {
public:
    static Expected<Window, Error> create(WindowDesc desc);

    bool isOpen() const noexcept;
    void pollEvents();
    NativeWindowHandle nativeHandle() const noexcept;

private:
    struct Impl;

    explicit Window(std::unique_ptr<Impl> impl) noexcept;

    std::unique_ptr<Impl> impl_;
};

}  // namespace loom
```

------

## 3. Pimpl 使用范围

**使用 pimpl（`std::unique_ptr<Impl>`）的对象：**

- 长期存在的门面 / 资源所有者：`Window`、`Renderer`、`RenderGraph`、`Material`、`Mesh`、`Texture`、`Buffer`、`DeletionQueue`。
- 需要隐藏平台或后端类型（GLFW / Vulkan / VMA）或实现状态的类。

**不使用 pimpl 的对象：**

- 值语义 / 数据契约：`WindowDesc`、`RenderItem`、`MaterialDesc`、`FrameParams`、`BoundingBox`、`MeshData`、`Expected`、`Error`、`SubmitContext`。这些保持可拷贝、可直接构造，不引入额外分配。
- 每帧上下文：`FrameContext`、`CommandBuffer`、`PassBuilder`。它们使用非拥有的 `Impl*` / 句柄指向帧内状态，**不做 owning pimpl**，避免每帧堆分配。

**规则：**

- 公开头文件只写 `struct Impl;` 与 `std::unique_ptr<Impl> impl_;`；`Impl` 定义在 `src/`。
- 析构、移动构造、移动赋值在 cpp 中 `= default`（头文件里 `Impl` 不完整）。
- 回调 / `user pointer` 指向稳定的 `Impl*`，不指向门面对象；门面移动不改变 `Impl` 地址。
- 门面类不用虚接口替代 pimpl；策略类仍使用纯虚接口。
- 代价是每个对象一次堆分配 + 一次间接访问；只用于长期对象，不用于热路径上下文。

------

## 4. 接口约束

- 公开头文件不暴露 Vulkan / GLFW 类型；原生句柄用 `void*` 的 `Native*` typedef 或不透明类型。
- 可能失败的公开 API 返回 `Expected<T, Error>`；定义期错误（如 `RenderGraph::compile`）按契约使用 `bool` + 日志。
- 前置条件违反用 `assert`；不要用异常做控制流。
- **前置声明集中管理**：跨模块的 Loom 类型前置声明统一写在 `include/loom/Predef.h`；头文件需要时 `#include <loom/Predef.h>`，不得在 `namespace loom` 内重复声明同一类型。`Predef.h` 只放 `class` / `struct` / 模板前置声明，不放定义、不放标准库头。新增公开类型时，同一次提交补充 `Predef.h`。
- 资源所有权遵循 `07` §5：`OwnedResource` / `ResourceView` / `BorrowedResource` / `SharedResource` 在类型上可见。
- 策略接口不持有 `Renderer` / `RenderGraph`；只通过 `FrameContext` / `SubmitContext` 接收帧内状态。
- **策略实现不进入公开头文件**：内置策略具体类定义在 `src/policy/`，公开头文件只声明接口与 `create*Policy()` 工厂（ADR-020）；具体类型名不导出。
- 公开 API 的参数和返回值必须能在 `07-LOOM-DATA-CONTRACTS.md` 中找到定义。

------

## 5. 迁移规则

ADR-018 之前写的契约使用 snake_case 方法名（如 `begin_frame`、`create_mesh`、`set_camera`）。迁移策略：

1. **Window 已迁移**：`isOpen`、`pollEvents`、`nativeHandle`；头文件改为 `Window.h`。
2. **数据契约已迁移**：`BoundingBox.h`、`MeshData.h`、`Camera.h`、`Mesh.h`、`Material.h`、`RenderItem.h`、`FrameContext.h`；`Material::setTexture` / `setUniform` 等方法名与文件名同时迁移。
3. **资源所有权已迁移**：`ResourceHandle.h`、`DeletionQueue.h`、`src/private/loom/internal/ResourceManager.h`、`include/loom/ExternalSemaphore.h`、`EscapeHatch.h`；`currentRetireValue` / `deletionQueue` / `onFrameSubmitted` / `notifyDestroyed` 等已改为 camelCase。
   `SyncPolicy`（`policy/SyncPolicy.h`）在实现时冻结为 camelCase：`createFrameSync` / `destroyFrameSync` / `submitAndSignal` / `waitForFrame` / `supportsTimeline` / `supportsExternalInjection`。
   `LifetimePolicy`（`policy/LifetimePolicy.h`）同时冻结：`acquire` / `retire` / `collectGarbage`。
   `CullPolicy`（`policy/CullPolicy.h`）冻结：`cull`；`FrameContext` 的 `timelineValue` / `swapchainImageIndex` / `frameIndex` / `elapsedTime` / `commandBuffer` 已迁移。
   `CommandBuffer` / `PassBuilder` / `RenderGraph` 已迁移：`bindMaterial` / `drawIndexed` / `setViewport` / `createTexture` / `writeSwapchain` / `addPass` / `exportDot` / `exportJson`。
   新增策略接口（`BackendPolicy` / `AllocatorPolicy` / `CommandPoolPolicy` / `PresentPolicy`）直接使用 camelCase。
4. 其余契约在对应模块实现时，代码与契约文档**同一次提交**迁移到 camelCase；不得只改代码或只改文档。
5. 新写的任何代码、示例、测试立即使用 camelCase，不等待全量迁移。
6. 迁移期间，如果某个方法尚未改名，实现必须与当前契约文档逐字一致。
7. 迁移完成后，`doc_check` / 代码评审应拒绝新的 snake_case 方法名。

------

## 6. 检查

- 代码评审：检查命名、所有权、错误处理、是否暴露原生类型。
- `python tools/doc_check/doc_check.py --frozen`：检查文档引用、ADR、契约测试映射。
- 构建与测试：`cmake --build ...`；`ctest -C Release`（`window_contract` 标记 `requires_display`）。
- 测试框架：使用 vendored GoogleTest（`loom::gtest`），测试函数用 `TEST(Suite, Name)`，断言用 `ASSERT_*` / `EXPECT_*`；不新增自建测试宏。`test/CMakeLists.txt` 用 `gtest_discover_tests()` 注册到 CTest。

------

## 7. 验证节奏

不要每改一处就运行全部用例；全量构建和 `ctest` 只在必要节点执行。

**单点修改：**

- 只编译并运行相关 target，例如 `--target renderer_contract`，再用 `--gtest_filter=Renderer.*` 或 `ctest -R "Renderer\."`。
- 示例改动只跑对应 smoke test，例如 `ctest -R "^sample_shadow_map$"`，或直接运行该示例 `--frames 1`。
- 文档 / 注释 / 格式修改只需 `doc_check` 或相关 target，不触发全量测试。

**批量验证：**

- 同一模块或同一能力域连续修改 5–8 处后，再统一运行该模块的 contract / sample 测试。
- 完成一个可交付切片时，运行一次完整 `cmake --build` + `ctest` + `doc_check`。

**必须全量验证的改动：**

- 公开头文件 / 数据契约 / 策略接口；
- CMake、third_party、import 库拆分等构建边界；
- 资源生命周期、同步、命令录制、allocator、swapchain 等核心路径；
- 提交 / 推送前的最终检查。

修改说明中应写明“本轮只跑了哪些相关测试”；不要在每次小改动后重复报告全量 200+ 用例。
