# Loom TODO

> 当前阶段：核心库与已发布辅助库接口已收敛；Debug/Release、golden、install_check 均已建立基线。后续只保留未完成项�?> 验证门槛：Debug/Release 构建、`ctest -L core`、`ctest -L samples`、`install_check`、`doc_check --frozen`�?
## Sample geometry policy

> Samples must not hand-roll cube/sphere/plane vertex or index generation. All
> primitive geometry must come from `loom-geometry`.

- [x] `subpass_demo`：删除本�?`makeCube(bool)`，改�?`geometry::makeCube(CubeOptions)`�?- [x] `point_lights`：删除本�?`makeSphere()`，改�?`geometry::makeSphere(SphereOptions)`�?- [x] `pbr_demo`：删除本�?`makeSphere()`，改�?`geometry::makeSphere(SphereOptions)`�?- [x] `normal_mapping`：删除本�?`makePlane()`；先�?`loom-geometry` �?plane/quad 增加 tangent 支持，再迁移�?- [x] 全量审计 `samples/`：禁止本�?`MeshData make*`、手�?`vertices.push_back` / `indices.push_back` 生成基础图元�?- [x] 增加 CI/脚本检查：发现 samples 内本�?primitive 生成器即失败�?- [x] 迁移后跑 Debug/Release samples、golden、`doc_check`�?
## ABI stability

> 目标：在 1.0 前建立可验证的稳�?ABI 策略；当前仍不承诺稳�?ABI�?
- [ ] 定义 published ABI 范围：`loom` + 已发布辅助库；`loom-ui` / `loom-world` 暂不纳入�?- [ ] 固定支持的编译器、MSVC 工具集、C++ 标准�?STL 版本矩阵�?- [ ] 公开头文�?ABI 审计：导出类改用 pimpl/不透明句柄，避�?STL 容器和模板实例暴露在边界�?- [ ] 统一导出宏与符号可见性，禁止泄漏内部符号；补 Windows DLL 导出检查�?- [ ] 建立 ABI 回归测试：用旧版 consumer 链接新库，检查符�?二进制兼容�?- [ ] 制定语义化版本、弃用周期和 ABI 破坏变更流程（ADR + release notes）�?- [ ] CI 增加 ABI check job；README �?`doc/07-LOOM-DATA-CONTRACTS.md` 同步 ABI 承诺�?
## Showcase / GitHub release

- [x] 新增 `samples/showcase`：复�?`scene_demo` 层级场景 + bloom/SSAO/天空 + 自动相机漫游，作�?GitHub 首屏演示�?- [x] README 增加 showcase 截图/GIF 与性能说明�?- [ ] 发布说明明确 `loom-ui` / `loom-world` 当前不纳入公开库面�?
## loom-ui 剩余工作

> UI 基础控件与布局已完成；以下仅保留未完成项�?
- [ ] `UISegmentedControl`
  - [ ] 点击命中、选中态、disabled、键盘切�?  - [ ] golden：未�?选中/disabled
- [ ] `UIToast`
  - [ ] 显示位置、持续时间、堆叠、点击穿�?  - [ ] golden + 自动消失测试
- [ ] `UIPicture`
  - [ ] fit/fill/保持宽高比、缺�?fallback、hover 开�?  - [ ] golden
- [ ] `UIRichLabel`
  - [ ] 多颜�?换行/measure、被动事�?  - [ ] golden
- [ ] `UILine / UISpacer`
  - [ ] 方向/厚度/比例、被动事�?  - [ ] golden
- [ ] 布局容器压力测试
  - [ ] HBox/VBox/Grid/Relative/Stack/Dock 嵌套、尺寸策略、重�?  - [ ] 固定场景 golden
- [ ] 纹理皮肤收尾
  - [ ] SegmentedControl/Toast/ScrollBar/List/Table/Tree 的图片皮�?  - [ ] 纹理状态禁止叠加颜色底/边框
  - [ ] 每类控件 blue-ui golden

## 性能 / 启动 backlog

### 窗口白屏 / 首帧延迟

> 已实现：窗口默认隐藏，`Renderer` 在首帧录制完成后自动 `show()`，避免设备/资产/管线初始化期间的白屏。

- [x] 窗口创建默认隐藏（`WindowDesc::visible = false`），`setFullscreen()` 保持调用前的可见性
- [x] 新增 `Window::show()` / `hide()` / `visible()`
- [x] `Renderer` 在首帧录制成功且未失败后自动显示窗口，样例无需逐个修改
- [ ] 增加启动阶段计时：窗口创建 / VulkanContext / 资产加载 / 首次 pipeline 创建 / 首次 present
- [ ] 启动时加载 `VkPipelineCache`，并在首帧前预热默认 forward pass 管线
- [ ] 大资产（`dragon.glb`、`Bee.glb`、KTX）异步加载或压缩，避免阻塞首帧
- [ ] Debug 验证层会放大首次管线/描述符创建耗时，发布前用 Release 对比确认

### 提交路径

- [ ] `CpuSortedSubmitPolicy` 使用预计算 64-bit 排序键 + 基数/桶排序
- [ ] per-command-buffer 绑定去重（pipeline / vertex / index / descriptor）
- [ ] `uploadUniforms` 建立 binding→uniform 索引，去掉 bindings×uniforms 扫描
- [ ] 评估每 draw `bind_mutex` 与 pipeline cache 全局锁的争用

### 同步 / 资源

- [ ] `waitForFrame` / `vkWaitForFences` 增加超时、错误上报与恢复路径
- [ ] async compute/transfer 信号量池化
- [ ] staging ring buffer 与批量上传，复用 transfer queue
- [ ] transient / aliased render graph attachment
- [ ] 多线程命令录制（需先移除每 draw 锁与全局状态）

### 资产 / CI

- [ ] `data/fonts` Gitee 子模块镜像或 vendor，避免 GitHub Actions 拉取失败
- [ ] CI 缓存 Vulkan SDK 与 sccache/ccache，拆分 Debug/Release job
- [ ] 纹理转 KTX2+zstd/BC/ASTC，GLB 用 Draco/meshopt，降低 clone 与加载时间
- [ ] 增加 benchmark / 启动耗时回归任务


### ����� / ����

- [x] `postfx_gallery`��`msaa` ������Ϊ `ssaa`��2x SSAA������ `msaa` ������
- [x] `RenderGraph` ���� `passCount()` / `setPassEnabled()`��`postfx_gallery` ִֻ�е�ǰЧ����Ҫ�� pass
- [x] `showcase` ���� `--aa fxaa|off`��FXAA ���ٻ��� UI
- [x] ���� MSAA��`TextureDesc` / `DepthDesc` ���� `sample_count`
- [x] ���� MSAA��ͼ��Դ��������� `rasterizationSamples`
- [x] ���� MSAA��dynamic rendering �� color resolve attachment
- [x] ���� MSAA��`RenderGraph` resolve ���塢��������Դ��������
- [x] ����/���ԣ�`postfx_gallery` ��ʵ 4x MSAA������������ contract ����
- [ ] legacy render pass �� MSAA resolve
- [ ] depth resolve��`VK_KHR_depth_stencil_resolve`���� MSAA ����
- [ ] MSAA multi-subpass
- [ ] SMAA / TAA
