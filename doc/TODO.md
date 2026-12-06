# Loom TODO

> 当前阶段：核心库与已发布辅助库接口已收敛；Debug/Release、golden、install_check 已建立基线。
> 验证门槛：Debug/Release 构建、`ctest -L core`、`ctest -L samples`、`install_check`、`doc_check --frozen`、hosted CI 绿色。
> 本文件只列未完成项。

## P0 当前阻塞

### Hosted CI

- [ ] 安装/定位 `vulkan-1.dll`，恢复 `windows-2022` 上的 Debug build 与 CPU/core tests
  - [ ] 重新设计 Vulkan runtime 获取方式；当前为绕过旧 SDK 缓存临时使用 `cache: false`
  - [ ] 确认最新提交的 CPU/core、ABI、policy job 全部通过
- [ ] CI 恢复绿色后，再启用 Vulkan SDK 缓存或改用包含 runtime 的缓存键

## P1 性能 / 启动

### 同步 / 资源

- [ ] 跨上传单次提交批处理（多个 async 上传合并为一次 transfer 提交）
- [ ] transient / aliased render graph attachment（设计见 `15` §15.9；需显式 opt-in 契约 + VMA alias，暂未实现）
- [ ] 多线程命令录制（需先移除每 draw 锁与全局状态）

## P2 抗锯齿 / 采样

- [ ] reference SMAA（需预计算 area/search LUT 资产）

## P2 资产 / 发布

- [ ] 纹理转 KTX2+zstd/BC/ASTC，GLB 用 Draco/meshopt，降低 clone 与加载时间
- [ ] 增加 benchmark / 启动耗时回归任务
