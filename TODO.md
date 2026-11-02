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
- [x] `CommandBuffer` 最小抽象接口（`bindMaterial` / `draw` / `drawIndexed` / 动态状态 / `escapeHatch`）
- [x] `SubmitContext` + `SubmitPolicy` 接口与工厂（`createCpuSortedSubmitPolicy` / `createImmediateSubmitPolicy`）
- [x] `SubmitPolicyContract`：recording fake 验证排序、逐 item `world_transform`、`override_material`、不跨帧持有
- [x] `BackendPolicy` / `AllocatorPolicy` / `CommandPoolPolicy` / `PresentPolicy` 接口、工厂与契约测试
- [x] `Profile` 纯数据 + `Simple()` / `Compatible()` / `LargeScene()` / `Expert()`（GPU / timeline 暂用 CPU 占位）
- [x] `RenderGraph` / `PassBuilder` 接口与 CPU 图执行实现
- [x] `RenderGraph` 定义期、依赖分析、环检测、swapchain 输出校验、`execute()`、`exportDot()` / `exportJson()`
- [x] `RenderGraphContract`：声明期、编译期、执行顺序、资源生命周期与导出
- [x] `Renderer` 与设备 / swapchain / 命令缓冲基础（Vulkan instance / surface / device / swapchain / acquire-submit-present；`RendererContract` 验证建帧与策略切换）
- [x] 默认 forward pass 注入、CPU 侧 cull → graph execute 帧循环；mesh / material 仍为 CPU 侧对象
- [x] 图资源（color / depth / buffer）Vulkan 后端创建与销毁
- [x] `compile()` 规划资源屏障与布局（Undefined → attachment → sampled），`execute()` 在 pass 前注入；`exportJson()` 输出 `barriers`
- [x] `RenderGraphBackend` + `VulkanGraphBackend`；`RenderGraphContract` / `RendererContract` 覆盖屏障计划、资源创建与离屏图执行（swapchain 最终布局仍由 `VulkanContext::endFrame` 负责）

## 下一步

### 1. Vulkan 后端

- [ ] `createMesh` / `createMaterial` 的 GPU 资源上传（staging、descriptor、pipeline；当前 `CommandBuffer::bindMaterial` 仍为 no-op）
- [ ] 用真实 Vulkan 实现替换 `TimelineSyncPolicy` / `FenceArraySyncPolicy` 占位
- [ ] `GpuDrivenSubmitPolicy` / `GpuCullPolicy` 的 compute 路径
- [ ] VMA 分配器接入（当前 `VmaAllocatorPolicy` 为对齐堆分配占位）

## 阻塞项

- [ ] CMake 未找到 VMA（`LOOM_FETCH_DEPS=OFF`）；Vulkan SDK 已安装于 `D:\vullkan-sdk`
- [ ] `RefCountLifetimePolicy` 依赖 `Texture` / `Buffer` 共享路径
- [ ] GLFW vendored 静态库的 `LNK4098` 运行时库警告
