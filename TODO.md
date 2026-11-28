# Loom TODO

> 当前阶段：核心库与已发布辅助库接口已收敛；Debug/Release、golden、install_check 均已建立基线。后续只保留未完成项�?> 验证门槛：Debug/Release 构建、`ctest -L core`、`ctest -L samples`、`install_check`、`doc_check --frozen`�?
## Sample geometry policy

> Samples must not hand-roll cube/sphere/plane vertex or index generation. All
> primitive geometry must come from `loom-geometry`.

- [ ] `subpass_demo`：删除本�?`makeCube(bool)`，改�?`geometry::makeCube(CubeOptions)`�?- [ ] `point_lights`：删除本�?`makeSphere()`，改�?`geometry::makeSphere(SphereOptions)`�?- [ ] `pbr_demo`：删除本�?`makeSphere()`，改�?`geometry::makeSphere(SphereOptions)`�?- [ ] `normal_mapping`：删除本�?`makePlane()`；先�?`loom-geometry` �?plane/quad 增加 tangent 支持，再迁移�?- [ ] 全量审计 `samples/`：禁止本�?`MeshData make*`、手�?`vertices.push_back` / `indices.push_back` 生成基础图元�?- [ ] 增加 CI/脚本检查：发现 samples 内本�?primitive 生成器即失败�?- [ ] 迁移后跑 Debug/Release samples、golden、`doc_check`�?
## ABI stability

> 目标：在 1.0 前建立可验证的稳�?ABI 策略；当前仍不承诺稳�?ABI�?
- [ ] 定义 published ABI 范围：`loom` + 已发布辅助库；`loom-ui` / `loom-world` 暂不纳入�?- [ ] 固定支持的编译器、MSVC 工具集、C++ 标准�?STL 版本矩阵�?- [ ] 公开头文�?ABI 审计：导出类改用 pimpl/不透明句柄，避�?STL 容器和模板实例暴露在边界�?- [ ] 统一导出宏与符号可见性，禁止泄漏内部符号；补 Windows DLL 导出检查�?- [ ] 建立 ABI 回归测试：用旧版 consumer 链接新库，检查符�?二进制兼容�?- [ ] 制定语义化版本、弃用周期和 ABI 破坏变更流程（ADR + release notes）�?- [ ] CI 增加 ABI check job；README �?`doc/07-LOOM-DATA-CONTRACTS.md` 同步 ABI 承诺�?
## Showcase / GitHub release

- [ ] 新增 `samples/showcase`：复�?`scene_demo` 层级场景 + bloom/SSAO/天空 + 自动相机漫游，作�?GitHub 首屏演示�?- [ ] README 增加 showcase 截图/GIF 与性能说明�?- [ ] 发布说明明确 `loom-ui` / `loom-world` 当前不纳入公开库面�?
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
