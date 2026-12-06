# Loom TODO

> 当前阶段：核心库与已发布辅助库接口已收敛；Debug/Release、golden、install_check 已建立基线。
> 验证门槛：Debug/Release 构建、`ctest -L core`、`ctest -L samples`、`install_check`、`doc_check --frozen`、hosted CI 绿色。
> 本文件只列未完成项；已完成工作归档在末尾。

## P0 当前阻塞

### Hosted CI

- [ ] 安装/定位 `vulkan-1.dll`，恢复 `windows-2022` 上的 Debug build 与 CPU/core tests
  - [x] CI 固定到 `windows-2022`
  - [x] gtest discovery 超时提高到 120s
  - [ ] 重新设计 Vulkan runtime 获取方式；当前为绕过旧 SDK 缓存临时使用 `cache: false`
  - [ ] 确认最新提交的 CPU/core、ABI、policy job 全部通过
- [ ] CI 恢复绿色后，再启用 Vulkan SDK 缓存或改用包含 runtime 的缓存键

## P1 ABI

> 目标：在 1.0 前建立可验证的稳定 ABI 策略；当前仍不承诺稳定 ABI。

- [x] 定义 published ABI 范围：`loom` + 已发布辅助库；`loom-ui` / `loom-world` 暂不纳入（`17` §1、`07` §0.5）
- [x] 固定支持的编译器、MSVC 工具集、C++ 标准、STL 版本矩阵（`17` §2，`abi_toolchain_matrix` 强制）
- [x] 公开头文件 ABI 审计：门面/资源类已用 pimpl，值类型按 §3.3 允许内联 STL（见 `17` §9）
- [x] `BufferView` / `QueryPool` / `RecordedCommands` 改 pimpl（符号基线不变；仅布局变更，pre-1.0 接受，见 `17` §9）
- [x] `LOOM_API` 导出宏与 544 符号 ABI 基线（`test/abi/loom_exports.json`）
- [x] 审计内部符号泄漏；补 Windows DLL 导出检查（`abi_exports`/`check_exports.py` dumpbin 基线；`detail` 导出为模板与白盒测试所需，见 `17` §8）
- [x] 建立 ABI 回归测试：`abi_symbol_regression`（冻结 published 符号不丢失）+ 强化 `abi_consumer`（链接并运行代表性 ABI 切片）；见 `17` §4
- [x] 制定语义化版本、弃用周期和 ABI 破坏变更流程（ADR-028 + `17` §5/§7 + release notes）
- [x] CI 已接入 `abi_exports` 与 Debug/Release policy 检查（待 P0 恢复）
- [x] README 与 `doc/07-LOOM-DATA-CONTRACTS.md` 同步 ABI 承诺（README 指向 `17` 与 `07` §0.5）

## P1 性能 / 启动

### 窗口白屏 / 首帧延迟

> 已实现：窗口默认隐藏，`Renderer` 在首帧录制完成后自动 `show()`。

- [x] 启动阶段计时：`LOOM_STARTUP_TIMING=1` 输出 validate/context/services+graph/total 与首帧耗时（窗口创建与资产加载在调用方）
- [x] 启动时加载/保存 `VkPipelineCache`（`LOOM_PIPELINE_CACHE=<path>`：创建时加载、销毁时写回）
- [ ] 首帧前预热 forward pass 管线（需按材质预创建，取决于材质创建时机）
- [x] 大资产异步加载：`prototype_demo` 在 worker 线程解析、主线程上传，窗口先显示（压缩见资产轨）
- [ ] Debug 验证层会放大首次管线/描述符创建耗时，发布前用 Release 对比确认

### 提交路径

- [x] `CpuSortedSubmitPolicy` 桶排序：按 pipeline 首次出现分桶 + 桶内 sort_key 排序（避免全量比较排序）
- [x] per-command-buffer 绑定去重（pipeline / vertex / index；descriptor 因 dynamic offset 每次变化暂不去重）
- [x] `uploadUniforms` 建立 binding→uniform 索引（材质创建时一次构建），去掉 bindings×uniforms 扫描
- [x] 评估 `bind_mutex` 与 pipeline cache 全局锁争用（见 `15` §15.7：bind_mutex 每材质粒度合适；pipeline cache 全局锁集中在冷启动，建议预热门控）

### 同步 / 资源

- [x] `waitForFrame` / `vkWaitForFences` 超时与错误上报（`SyncPolicy::waitForFrame` 返回 `Expected`，有界 5s；ADR-031）
- [x] async compute/transfer 信号量池化（`VulkanContext::acquireSemaphore` / `releaseSemaphore`，复用而非每次创建/销毁）
- [x] staging 缓冲区复用（同步上传路径：持久 host-visible scratch，按需增长，省去每次分配）
- [x] async staging ring 分片复用（buffer + image 共用持久映射缓冲，wrap 时 drain 回收；非每次分配）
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

- [x] 核心 MSAA：`TextureDesc` / `DepthDesc` 增加 `sample_count`
- [x] 核心 MSAA：图资源创建与管线 `rasterizationSamples`
- [x] 核心 MSAA：dynamic rendering 的 color resolve attachment
- [x] 核心 MSAA：`RenderGraph` resolve 语义、屏障与资源生命周期
- [x] depth resolve：`PassBuilder::resolveDepth()` + `DepthResolveMode`
- [x] 样例/测试：`postfx_gallery` 真实 4x MSAA、能力回退、depth resolve 与 contract 测试
- [x] legacy render pass 的 MSAA color/depth resolve（RenderPass2 resolve attachments；`postfx_gallery --effect msaa` 强制 legacy 模式测试）
- [x] MSAA multi-subpass（`SubpassDesc::resolve_color`/`resolve_depth`，RenderPass2；`subpass_demo --mode msaa`）
- [x] TAA（`taa_demo`；`PassBuilder::readCrossFrame`，ADR-030）
- [x] SMAA-style 形态学 AA（LUT-free 近似，`smaa_demo`）
- [ ] reference SMAA（需预计算 area/search LUT 资产）

## P2 资产 / 发布

- [ ] 纹理转 KTX2+zstd/BC/ASTC，GLB 用 Draco/meshopt，降低 clone 与加载时间
- [ ] 增加 benchmark / 启动耗时回归任务
- [x] 发布说明明确 `loom-ui` / `loom-world` 当前不纳入公开库面（`CHANGELOG.md` 0.6.0 ABI and publication notes）

## P2 样例架构

- [x] `samples/common/Passes.h`：组合式 `addCallbackPass` / `addScenePass`
- [x] `samples/common/FullscreenPasses.h`：组合式 `addFullscreenPass`
- [x] `showcase` / `shadow_demo` 已迁移到 pass helpers
- [x] `postfx_gallery` 的 scene / fullscreen / `scene_msaa` / `display` 全部迁移
- [x] 评估把通用 pass helpers 上移到 `loom-effex` —— 结论保留在 `samples/common`，理由见 `14` §14.5.1

## 已完成归档

### Sample geometry policy

- [x] `subpass_demo` 改用 `geometry::makeCube(CubeOptions)`
- [x] `point_lights` / `pbr_demo` 改用 `geometry::makeSphere(SphereOptions)`
- [x] `normal_mapping` 迁移到 `loom-geometry` plane/quad tangent 支持
- [x] 全量审计 `samples/`，禁止本地 primitive 生成器
- [x] CI/脚本检查本地 primitive 生成
- [x] Debug/Release samples、golden、`doc_check` 通过

### 窗口首帧

- [x] 窗口创建默认隐藏（`WindowDesc::visible = false`）
- [x] 新增 `Window::show()` / `hide()` / `visible()`
- [x] `Renderer` 首帧录制成功后自动显示窗口
- [x] `setFullscreen()` 保持调用前可见性

### Showcase / 发布基础

- [x] `samples/showcase`：层级场景 + bloom/SSAO/天空 + 自动相机漫游
- [x] README 增加 showcase 截图/GIF 与性能说明

### 资源 / 文档 / CI 基础

- [x] `data/fonts` 子模块公开；GitHub Actions Checkout 通过
- [x] `TODO.md` 转为 UTF-8，清理历史乱码
- [x] `BorrowedResource` 构造改为 `explicit`，禁止裸指针隐式生成 `ResourceView`
- [x] `include/loom/internal/*` 迁入 `src/private/loom/internal`
- [x] `ResourceView` 生命周期负面测试
- [x] `doc/18-LOOM-DESIGN-REVIEW.md` P1 状态同步
