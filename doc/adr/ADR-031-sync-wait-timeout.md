# ADR-031: 同步等待超时与错误上报

| 项 | 内容 |
| --- | --- |
| 状态 | Accepted（2026-12-05） |
| 决策 | `SyncPolicy::waitForFrame` 返回 `Expected<void, Error>`；等待使用有界超时；超时/设备丢失上报错误，帧循环跳过该帧而非永久阻塞 |
| 影响 | `SyncPolicy.h`、`SyncPolicies.cpp`、`FrameDriver`、`VulkanContext::beginFrame`、contract test |

## 上下文

原 `SyncPolicy::waitForFrame` 返回 `void`，内部使用 `UINT64_MAX` 无限等待 fence/semaphore。GPU 挂起或设备
丢失时应用会永久阻塞，且无法上报错误或恢复。

## 决策

- `SyncPolicy::waitForFrame` 改为 `Expected<void, Error>`。
- Timeline / FenceArray 使用有界超时（5s）；`VK_TIMEOUT` 返回错误，其它失败返回错误；External 直接返回成功。
- `FrameDriver::prepareFrameSlot` 返回 `bool`；等待失败时打印错误并让 `beginFrame` 返回无效
  `FrameContext`（跳过该帧）。
- 等待失败时不复用帧槽（不 reset command pool、不 destroy sync），避免使用仍在途的资源。
- `VulkanContext::beginFrame` 的内部 fence 等待同样改为有界超时（其已返回 `Expected`）。

## 备选方案

| 方案 | 做法 | 否决理由 |
| --- | --- | --- |
| A（采纳） | `Expected` + 有界超时 | 可上报、可跳过；需改公开签名 |
| B | 保持 `void` + 无限等待 | 永久阻塞、无法上报 |
| C | `void` + 超时后静默返回 | 可能在资源在途时继续，产生错误 |

## 后果

- GPU 挂起时不再永久卡死；设备丢失仍属致命，会持续上报错误。
- 公开接口变更（pre-1.0）；导出符号集不变，但 `SyncPolicy` vtable 布局变化。

## 与五条信念的对照

- **可调试性是架构的一部分**：挂起/丢失可见、可诊断。
- **契约先于实现**：等待语义写入策略契约。
