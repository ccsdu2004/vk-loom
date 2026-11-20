# ADR-026: 异步 transfer / compute 队列

| 项 | 内容 |
| --- | --- |
| 状态 | Accepted（2026-11-19） |
| 决策 | 探测独立 transfer / compute 队列并回退 graphics；`submitAsync` 用 token 管理 staging / fence |
| 影响 | `VulkanContext`、`Renderer`、`DeviceCapabilities`、samples、`RendererContract` |

## 上下文

`VulkanContext` 只请求 graphics / present 队列，所有上传和 compute 都在主帧
command buffer 中录制并提交到 graphics queue。示例无法展示后台上传或 compute
与图形重叠，也无法验证设备是否提供独立队列。

## 决策

- 设备选择阶段探测独立 compute family（`COMPUTE` 且无 `GRAPHICS`）与独立
  transfer family（`TRANSFER` 且无 `GRAPHICS` / `COMPUTE`）。
- 创建 device 时按唯一 family 请求队列，并暴露
  `computeQueue()` / `transferQueue()`、family 与 `supportsDedicated*()`；
  没有独立 family 时回退 graphics queue。
- `VulkanContext::submitAsync` 使用独立的 transfer / compute command pool 与
  fence 提交录制回调，保留 staging buffer 直到 token 等待/轮询完成。
- `Renderer::uploadBufferAsync` 用 staging → device-local 传输并返回
  `AsyncBufferUpload{ buffer, token }`；`Renderer::enqueueAsyncCompute` 将
  `CommandBuffer` 计算录制提交到 compute queue。
- `PassBuilder::setComputeQueue()` 标记的 RenderGraph pass 通过
  `AsyncSubmitter` 在 compute queue 单独录制；graphics 提交等待该 pass 的
  binary semaphore，因此 compute 与图形可以重叠且结果顺序正确。
- 异步上传目标 buffer / image 以 concurrent sharing 创建（graphics +
  transfer），避免跨 family 的额外所有权转移屏障；`AllocatorPolicy` 的
  VMA 实现同样读取 `concurrent_families`，保证 policy allocator 路径一致。
- 每次异步上传同时 signal 一个 binary semaphore；下一次 graphics 提交把它
  作为 extra wait，建立设备侧跨队列 memory dependency，不再只依赖 CPU
  fence 等待。上传完成后的 semaphore 在帧槽复用时回收。
- `LOOM_DISABLE_DEDICATED_TRANSFER_QUEUE` / `LOOM_DISABLE_DEDICATED_COMPUTE_QUEUE`
  可强制回退到 graphics queue，用于验证 fallback 路径。
- 能力通过 `DeviceCapabilities::dedicated_compute_queue` /
  `dedicated_transfer_queue` 暴露；示例与契约测试在无独立队列时走回退路径。

## 后果

- 上传/计算可以脱离主帧提交；调用方负责在读取结果前等待 token。
- `uploadBufferAsync` / `uploadTextureAsync` 复用同一提交基础设施；异步纹理
  包含 mip 生成并以 concurrent sharing 创建，避免跨队列所有权转移。
