# Loom TODO

> 当前阶段：主库审查 P0 已全部完成；以下仅保留未完成项。
> 验证门槛：`cmake --build build --config Debug`、`ctest --test-dir build -C Debug`、`python tools/doc_check/doc_check.py --frozen`。

## 主库剩余问题（2026-11-21）

### P1 设计债 / 性能

- [ ] `BackendPolicy` 实际无效（真正选择靠 `LOOM_FORCE_LEGACY_RENDER_PASS`）；`PresentPolicy::resolveMode()/frameRateLimit()` 未使用
- [ ] `Manual`/`Auto` lifetime 行为相同，`RefCount` 对资源不可达
- [x] `LifetimeTokenTracker` / `CommandPoolPolicy::pools_` 加锁；新增并发契约测试
- [ ] `setAllocatorPolicy` 默认 VMA 下永久拒绝，实际不可用
- [x] `Material::bindings()/pushConstantData()` 改为返回深拷贝（`Binding` 持有 vector），新增稳定性测试
- [x] `PassBuilder` 禁止拷贝/移动，明确仅在 `addPass` 回调内有效；新增编译期测试
- [ ] `MeshData` / `builtin::meshes` 失败静默返回空网格，无法区分失败
- [ ] 外部资源无法入图；单 pass 多 color 只取第一个；`writeSwapchain` 覆盖 `write(texture)`；`setSubpasses` 分支跳过 callback/draws
- [x] 纹理 layout 跟踪：`Texture` 记录当前 `VkImageLayout`，graph transition 与上传/回读/清空/拷贝同步更新；`readTexture`/`clearTexture`/`blitTexture` 从实际 layout 过渡并恢复，不再假定 `SHADER_READ_ONLY_OPTIMAL`
- [x] `gpu_resources` 弱引用表在 `finalizeFrame` 清理失效项
- [ ] 性能：剩余资源销毁/回读 `vkDeviceWaitIdle`；每 bind 堆分配 + 全局互斥
- [ ] 错误吞掉：`RenderGraph::compile()` 返回 bool、`execute()` 返回 void，失败仅 `fprintf` 且仍 present

### 测试缺口

- [ ] 同材质多纹理 / 多 pass、>1024 次 uniform 绑定
- [ ] 真实 GPU timeline 释放、graphics→compute 同帧依赖、存储写排序
- [ ] swapchain/acquire/submit 失败恢复路径
- [ ] runtime-array 关闭时多纹理、sampler 热更新生效
- [ ] 并发 bind/updateMaterialSamplers、多线程命令池
- [ ] `DeletionQueue` 析构 / re-entrant / 顺序
- [ ] `PassBuilder` 生命周期、`FrameContext` 帧后使用
