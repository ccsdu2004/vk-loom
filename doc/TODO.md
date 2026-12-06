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

### 窗口白屏 / 首帧延迟

> 已实现：窗口默认隐藏，`Renderer` 在首帧录制完成后自动 `show()`。

- [ ] 首帧前预热 forward pass 管线（需按材质预创建，取决于材质创建时机）
- [ ] Debug 验证层会放大首次管线/描述符创建耗时，发布前用 Release 对比确认

### 同步 / 资源

- [ ] 跨上传单次提交批处理（多个 async 上传合并为一次 transfer 提交）
- [ ] transient / aliased render graph attachment
- [ ] 多线程命令录制（需先移除每 draw 锁与全局状态）

## P2 loom-ui

> UI 基础控件与布局已完成；以下为剩余控件。

- [ ] `UISegmentedControl`
  - [ ] 点击命中、选中态、disabled、键盘切换
  - [ ] golden：未选中/选中/disabled
- [ ] `UIToast`
  - [ ] 显示位置、持续时间、堆叠、点击穿透
  - [ ] golden + 自动消失测试
- [ ] `UIPicture`
  - [ ] fit/fill/保持宽高比、缺失 fallback、hover 开关
  - [ ] golden
- [ ] `UIRichLabel`
  - [ ] 多颜色换行/measure、被动事件
  - [ ] golden
- [ ] `UILine / UISpacer`
  - [ ] 方向/厚度/比例、被动事件
  - [ ] golden
- [ ] 布局容器压力测试
  - [ ] HBox/VBox/Grid/Relative/Stack/Dock 嵌套、尺寸策略、重排
  - [ ] 固定场景 golden
- [ ] 纹理皮肤收尾
  - [ ] SegmentedControl/Toast/ScrollBar/List/Table/Tree 的图片皮肤
  - [ ] 纹理状态禁止叠加颜色底/边框
  - [ ] 每类控件 blue-ui golden

## P2 抗锯齿 / 采样

- [ ] reference SMAA（需预计算 area/search LUT 资产）

## P2 资产 / 发布

- [ ] 纹理转 KTX2+zstd/BC/ASTC，GLB 用 Draco/meshopt，降低 clone 与加载时间
- [ ] 增加 benchmark / 启动耗时回归任务
