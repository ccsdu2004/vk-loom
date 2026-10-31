# Loom TODO

> 当前阶段：数据契约、资源所有权、同步 / 生命周期 / 剔除策略已落地。
> 验证门槛：`cmake --build build --config Debug`、`ctest --test-dir build -C Debug`、`python tools/doc_check/doc_check.py --frozen`。

## 已完成

- [x] `BoundingBox` / `MeshData` / `Camera` 数据契约
- [x] `Window`（GLFW）与 `window_contract`
- [x] `OwnedResource` / `ResourceView` / `BorrowedResource` / `SharedResource`
- [x] `DeletionQueue` / `ResourceManager` / `ExternalSemaphore`
- [x] `RenderItem` / `MaterialDesc` / `Mesh` / `Material` / `FrameParams`
- [x] `FrameContext` 只读接口
- [x] `SyncPolicy`（外部同步）/ `LifetimePolicy`（Auto、Manual）/ `CullPolicy`（None、Frustum）
- [x] 策略实现隐藏到 `src/policy`，公开 `create*Policy()` 工厂（ADR-020）
- [x] `Predef.h` 统一前置声明；GoogleTest + `gtest_discover_tests`
- [x] `doc_check` 与 ADR 索引

## 下一步

### 1. `CommandBuffer` + `SubmitPolicy`

- [ ] `include/loom/CommandBuffer.h`：最小抽象接口（`bindMaterial` / `draw` / `drawIndexed` / 动态状态 / `escapeHatch`）
- [ ] `include/loom/policy/SubmitPolicy.h`：`SubmitContext` + `SubmitPolicy` 接口
- [ ] 工厂：`createCpuSortedSubmitPolicy()` / `createImmediateSubmitPolicy()`
- [ ] 测试用 recording fake 验证：
  - [ ] 按 `sort_key` / pipeline 排序
  - [ ] 逐 item 写入 `world_transform`（默认 binding 1）
  - [ ] `override_material` 优先且不改变 item 集合
  - [ ] 不跨帧持有 `SubmitContext`
- [ ] 契约测试 `test/contract/SubmitPolicyContract.h`

### 2. Profile 与剩余策略

- [ ] `Profile` 纯数据 + `Simple()` / `Compatible()` / `LargeScene()` / `Expert()`（`src/Profile.cpp`，内部调用 `create*Policy()`）
- [ ] `BackendPolicy` / `AllocatorPolicy` / `CommandPoolPolicy` / `PresentPolicy` 接口与工厂
- [ ] `RenderGraph` / `PassBuilder` 接口

## 阻塞项

- [ ] Vulkan SDK 未找到：`Renderer`、`TimelineSyncPolicy`、`FenceArraySyncPolicy`、GPU 相关策略无法实现/验证
- [ ] `RefCountLifetimePolicy` 依赖 `Texture` / `Buffer` 共享路径
- [ ] GLFW vendored 静态库的 `LNK4098` 运行时库警告
