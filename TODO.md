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
- [x] `MeshData` / `builtin::meshes` 新增 `tryFrom*` / `tryMake*` 返回 `Expected`；原便捷函数保留空网格回退；补充错误路径测试
- [ ] 外部资源无法入图；单 pass 多 color 只取第一个；`writeSwapchain` 覆盖 `write(texture)`；`setSubpasses` 分支跳过 callback/draws
- [x] 纹理 layout 跟踪：`Texture` 记录当前 `VkImageLayout`，graph transition 与上传/回读/清空/拷贝同步更新；`readTexture`/`clearTexture`/`blitTexture` 从实际 layout 过渡并恢复，不再假定 `SHADER_READ_ONLY_OPTIMAL`
- [x] `gpu_resources` 弱引用表在 `finalizeFrame` 清理失效项
- [x] 每 bind 的全局互斥改为 per-material `bind_mutex`
- [ ] 性能：剩余资源销毁/回读 `vkDeviceWaitIdle`；每 bind 仍有 `bindingSnapshot` 堆分配
- [x] `RenderGraph::lastError()` 暴露 compile/execute/async pass 失败信息
- [ ] 失败帧策略：graph 编译失败时 `Renderer::endFrame` 仍 present（需决定跳过呈现或清屏呈现）

### 测试缺口

已覆盖（保留记录）：同材质多纹理/多 pass、PassBuilder 生命周期、FrameContext 帧后失效、GPU 完成推进的延迟删除、存储写排序、Lifetime/CommandPool 并发、runtime-array 关闭时多纹理校验、material 深拷贝、纹理 layout 回读。

- [ ] >1024 次 uniform 绑定（切片环回绕）
- [ ] swapchain/acquire/submit/present 失败注入与恢复
- [ ] runtime-array 关闭时的实际多纹理渲染回退（不仅是校验失败）
- [ ] 并发 bind / updateMaterialSamplers
- [x] `DeletionQueue` 析构 / re-entrant / 顺序（已补测试并实现）
- [ ] `gpu_resources` 失效项清理
- [ ] 纹理 layout 恢复后继续采样/作为附件的 validation-clean 断言
