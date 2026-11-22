# Loom 核心测试 Offscreen 迁移方案

> 状态：Implemented
> 范围：`test/contract` 中并入 `loom_core_tests` 的 loom 核心契约测试。
> 目标：让绝大多数 `Renderer` 功能测试脱离窗口和 swapchain，在 headless / offscreen 模式下运行。

## 13.1 背景

当前 `loom_core_tests` 中：

- `Renderer.*` 共 77 个测试。
- 约 57 个测试通过 `Window` 创建 `Renderer`，实际只验证渲染功能，不验证窗口或呈现。
- `Window.*` 共 6 个测试，测试窗口 API 本身。
- Release 配置下，失败集中在窗口/swapchain 路径；纯 headless/offscreen 测试通过率更高。

因此将功能性 `Renderer` 测试迁移到 `Renderer::createHeadless` + 离屏附件，可以：

1. 降低 CI 对显示环境的依赖。
2. 减少窗口创建、swapchain 重建、present 失败带来的噪声。
3. 让窗口/swapchain 测试集中在一个小型 `requires_display` 套件中。
4. 提高 Release 下核心库测试的稳定性。

## 13.2 分类原则

### A. 应迁移到 offscreen

满足以下条件的测试：

- 只用 `Window` 创建 `Renderer`，不检查窗口尺寸、鼠标、关闭、resize。
- 只渲染到离屏纹理，然后 `readTexture` 校验像素。
- 只验证 graph、material、mesh、compute、query、async、descriptor、texture layout 等核心能力。
- 不调用 `writeSwapchain()`，或调用它只是为了让 graph 有 present 输出。

迁移方式：

```cpp
// before
Window window = requireWindow(...);
auto renderer = tryRenderer(window, Profile::Simple());

// after
auto renderer = Renderer::createHeadless(64, 64, Profile::Simple());
```

### B. 必须保留在 display 套件

以下测试不能迁移：

- `Window.*` 全部测试。
- swapchain 创建、resize、recreate、acquire 失败。
- `PresentPolicy::resolveMode` 的 swapchain 选择。
- `writeSwapchain()` / present 行为。
- `LOOM_TEST_FAIL_ACQUIRE` / `LOOM_TEST_FAIL_PRESENT`。
- 失败帧跳过 present 的端到端验证。
- 依赖真实 surface 的 present mode 回退。
- 窗口最小化、DPI、全屏等窗口行为。

这些统一标记 `requires_display`，在无显示环境中通过 `ctest -LE requires_display` 跳过。

### C. 可拆分测试

部分测试同时覆盖 offscreen 功能和 present 行为，建议拆分：

- 功能部分迁移到 headless。
- 仅保留 present/swapchain 的少量断言到 display 套件。

## 13.3 迁移规则

1. 使用 `Renderer::createHeadless(width, height, profile)`。
2. 图必须存在至少一个离屏写入目标；不再要求 swapchain 输出。
3. 删除或改写 `writeSwapchain()` pass：
   - 改为 `builder.createTexture(...)` + `builder.write(...)`。
   - 若 graph 设置 `setRequireSwapchain(true)`，改为 `setRequireSwapchain(false)`。
4. 读回统一使用 `renderer.readTexture(handle)`。
5. 多 subpass / MRT / input attachment 测试继续使用离屏附件。
6. compute / async / query 测试使用 headless renderer。
7. 删除仅为 present 服务的 `FrameContext::swapchainImageIndex()` 断言。
8. 不修改测试意图；只替换宿主与输出目标。
9. 保留必要的 `rendererWaitIdle`，避免读回前 GPU 未完成。
10. 迁移后的测试不得依赖 `LOOM_FORCE_LEGACY_RENDER_PASS`，除非测试目标就是 legacy render pass。

## 13.4 建议的测试分层

### `core_tests_offscreen`

- 无窗口、无 swapchain。
- 可在无显示环境运行。
- 包含 Data、Resource、Policy、RenderGraph、PassBuilder、Material、Mesh、大部分 Renderer 功能测试。

### `core_tests_display`

- 标记 `requires_display`。
- 包含 `Window.*` 与 swapchain/present/acquire/resize 测试。
- 在 CI 无显示环境使用 `ctest -LE requires_display` 跳过。

### `renderer_contract_legacy`

不再全量重跑 `Renderer.*`。只保留显式 legacy-only 测试列表，例如：

- `InputAttachmentReadsPreviousPassTexture`
- `MultiSubpassReadsPreviousSubpassOutput`
- `MultipleMultiSubpassPassesCoexistInFrame`
- 其他必须强制 `LOOM_FORCE_LEGACY_RENDER_PASS=1` 的测试

## 13.5 优先迁移清单

### 高优先级：直接改为 headless

- `RejectsEmptyProfile`
- `DefaultCameraProvidesFrameParams`
- `SimpleProfileRunsFrames`
- `FenceArrayProfileRunsFrames`
- `SwitchSyncPolicyTimelineToFenceArray`
- `DepthMaterialRunsFrames`
- `CustomDepthFormatRunsFrames`
- `CreateTextureUploadsPixels`
- `TextureCopyClearAndReadback`
- `TextureArraysAndMipLevelsUpload`
- `UploadsSingleChannelTexture`
- `MultiColorAttachmentsWriteEachOutput`
- `InputAttachmentReadsPreviousPassTexture`
- `MultiSubpassReadsPreviousSubpassOutput`
- `MultipleMultiSubpassPassesCoexistInFrame`
- `LoadOpPreservesAttachmentContents`
- `InstancedDrawUsesInstanceBuffer`
- `ReportsPerPassGpuTimings`
- `RecordedCommandsExecuteComputeWork`
- `SharedMaterialUsesPerRecorderUniformSlices`
- `SharedMaterialUsesPerDrawUniformSlices`
- `ComputePassWritesStorageBuffer`
- `GraphAsyncComputePassWritesStorageBuffer`
- `AsyncComputeSubmissionCompletes`
- `AsyncBufferUploadCompletes`
- `AsyncTextureUploadCompletes`
- `StorageImageRuntimeArrayFeedsGraphicsPass`
- `RuntimeArrayTexturesRenderFallbackWithoutDescriptorIndexing`
- `SharedMaterialKeepsPerDrawTextureBindings`
- `MaterialUsesPerItemTransformStorage`
- `MaterialSupportsStorageBufferAndPushConstants`
- `MaterialSupportsGeometryShader`
- `MaterialSupportsTessellationShaders`
- `TexelBufferViewBindsToMaterial`
- `MeshUploadsVertexBuffer`
- `MeshUploadsIndexedBuffers`
- `MeshDestroyAfterRendererIsSafe`
- `MaterialCreatesGpuResources`
- `DefaultForwardPassSubmitsItems`
- `GraphResourcesCreateAndTransition`
- `GraphTextureArrayUsesArrayView`
- `PolicyChangeMidFrameIsRejected`
- `LargeSceneRunsGpuDrivenFrames`
- `GpuDrivenReadbackReflectsCulling`
- `GpuDrivenMergesVisibleRunIntoMultiInstanceCommand`
- `GpuDrivenFallsBackWhenRunIsPartiallyCulled`
- `DedicatedQueuesFallBackWhenDisabled`
- `FeatureGatesCanBeDisabled`
- `UpdatesMaterialElementSamplersAtRuntime`
- `ConcurrentBindAndUpdateMaterialSamplers`
- `FinalizeFrameDropsExpiredGpuRegistrations`
- `TextureLayoutRestoredAfterReadbackAndReuse`
- `ExternalTextureCanBeImportedIntoGraph`
- `SinglePassWritesAllColorAttachments`
- `SetAllocatorPolicyWithLiveAllocations`
- `SharedMaterialWrapsUniformSlicesAfter1024Binds`

### 保留 display 套件

- `Window.WindowCreateRejectsZeroSize`
- `Window.WindowCreateReportsFramebufferSize`
- `Window.WindowMovePreservesHandle`
- `Window.WindowResizeUpdatesFramebufferSize`
- `Window.WindowReportsMouseState`
- `Window.WindowCloseSetsNotOpen`
- `Renderer.PresentPolicyResolveModeSelectsSwapchainMode`
- `Renderer.CompileFailureSkipsPresentAndRecovers`
- `Renderer.RecoversFromInjectedFrameFailures`（acquire/present 部分）
- 其他显式依赖 swapchain 尺寸、present、surface 的测试

## 13.6 Release 验证发现

Release 配置下曾出现窗口/swapchain 路径失败：

- `Renderer.SimpleProfileRunsFrames`
- `Renderer.SwitchSyncPolicyTimelineToFenceArray`
- `Renderer.DepthMaterialRunsFrames`
- `Renderer.MultiColorAttachmentsWriteEachOutput`
- `Renderer.ReportsPerPassGpuTimings`
- `Renderer.PushDescriptorMaterialRunsFrames`
- `Renderer.LargeSceneRunsGpuDrivenFrames`
- `Renderer.UpdatesMaterialElementSamplersAtRuntime`
- `Renderer.ConcurrentBindAndUpdateMaterialSamplers`
- `Renderer.RecoversFromInjectedFrameFailures`
- `renderer_contract_legacy`

迁移后应达到：

1. `core_tests_offscreen` 在 Release 下全部通过。
2. 剩余窗口/swapchain 失败仅出现在 `core_tests_display`，便于单独定位。
3. 若迁移后仍有 offscreen 失败，说明是真实核心库问题，不再由窗口路径掩盖。

## 13.7 验证命令

```powershell
cmake --build build --config Release
ctest --test-dir build -C Release -L core -LE requires_display --output-on-failure
ctest --test-dir build -C Release -L core -L requires_display --output-on-failure
python tools/doc_check/doc_check.py --frozen
```

## 13.8 实施状态

- [x] 增加 headless 测试辅助函数
- [x] 迁移高优先级 Renderer 测试
- [x] 拆分 display-only 断言
- [x] 调整 ctest 标签与 legacy 列表
- [x] Release 下验证 offscreen 套件
- [x] 更新本文件的最终测试数量

## 13.9 最终结果

- `Renderer.*`：74 个 offscreen，3 个 display-only。
- `Window.*`：6 个 display-only。
- ctest 分层：
  - offscreen：`ctest -L core -LE requires_display`，285 个测试。
  - display：`ctest -L core -L requires_display`，10 个测试（含 legacy）。
- Debug：`ctest -C Debug -L core` 295/295 通过。
- Release：`ctest -C Release -L core` 295/295 通过。
- 修复了失败帧/跳过 present 时 `render_finished` 二元信号量未消费导致的 Release 卡死。
- `image_available` 仍按原路径恢复；`present=false` 时只 signal timeline，不 signal `render_finished`。
