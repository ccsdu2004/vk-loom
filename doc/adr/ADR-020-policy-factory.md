# ADR-020：策略实现隐藏与工厂构造

| 项 | 内容 |
| --- | --- |
| 状态 | Accepted（2026-10-31） |
| 决策 | 公开头文件只保留策略接口与值类型；内置实现放在 `src/policy`，由 `create*Policy()` 返回 `std::unique_ptr<Interface>` |
| 影响 | `include/loom/policy/*.h`、`src/policy/*.cpp`、`06-LOOM-CHOICE-POINTS.md` §2.10、`07-LOOM-DATA-CONTRACTS.md` §9、`08-LOOM-LARGESCENE.md` 示例 |

## 1. 背景

策略头文件最初同时声明接口和内置具体类：

- `LifetimePolicy.h` 暴露 `detail::LifetimeTokenTracker` 与容器成员；
- `SyncPolicy.h` 暴露 `ExternalSyncPolicy` 的 `ExternalSemaphore&` 成员布局；
- `CullPolicy.h` 暴露 `NoneCullPolicy` / `FrustumCullPolicy` 类型名。

这违反“公开头文件只暴露契约”的方向，也让实现细节（锁、容器、glm）进入使用者的编译依赖。

## 2. 决策

- `include/loom/policy/*.h` 只保留纯虚接口、值类型（`FrameSync` / `FrameSignal` / `LifetimeToken`）和工厂声明。
- 具体策略类定义在 `src/policy/*.cpp` 的匿名命名空间中，不导出类型名。
- 工厂统一命名为 `create<Name>Policy(...)`，返回 `std::unique_ptr<Interface>`。
- `Profile::Simple()` / `Compatible()` / `LargeScene()` 在实现层调用这些工厂。

```cpp
// policy/LifetimePolicy.h
std::unique_ptr<LifetimePolicy> createAutoLifetimePolicy();

// policy/CullPolicy.h
std::unique_ptr<CullPolicy> createFrustumCullPolicy();
```

## 3. 备选方案

| 方案 | 做法 | 否决理由 |
| --- | --- | --- |
| A（采纳） | 接口公开，实现放 src，工厂返回接口指针 | 隐藏实现细节，保持策略可替换 |
| B | 保持具体类公开 | 实现细节泄漏；修改实现会改动公开头文件 |
| C | 只前向声明具体类，定义放 src | 使用者仍无法 `make_unique`，且仍暴露类型名，不如工厂直接 |
| D | 用 pimpl 包装每个具体策略 | 策略本身是接口实现，pimpl 只是多一层分配 |

## 4. 契约

- 公开策略头文件不得包含 `<mutex>` / `<unordered_set>` / `<map>` 等实现容器。
- 工厂返回非空 `unique_ptr`；需要参数的策略由工厂参数表达（如 `createExternalSyncPolicy(ExternalSemaphore&)`）。
- 使用者仍可实现 `SyncPolicy` / `LifetimePolicy` / `CullPolicy` 等接口，用 `std::make_unique` 注入 `Profile`。
- `name()` 保留在接口上，用于日志与 `export_json()`；不依赖 `typeid`。
- 内置具体类不提供公开类型名，测试通过工厂与接口断言行为。

## 5. 影响面

| 维度 | 影响 |
| --- | --- |
| 公开 API | 具体策略类型从公开头文件移除；新增 `create*Policy()` 工厂 |
| 公开头文件 | `policy/*.h` 只保留接口、值类型与工厂声明 |
| 实现 | 具体类移到 `src/policy/*.cpp`；`Profile` 实现改用工厂 |
| 测试 | 契约测试改用 `create*Policy()`，行为断言不变 |
| 文档 | `06` §2.10 构造约定、`07` §9 接口、`08` 示例同步更新 |
