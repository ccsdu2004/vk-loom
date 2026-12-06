# Loom ADR 索引

> 本目录记录影响公开 API 或架构边界的决策。每条 ADR 的完整论证在 `ADR-NNN-*.md`；当前 001–013、016 以本索引的摘要为准，待拆分单文件；014 / 015 / 017 / 018 / 019 / 020 / 021 / 022 / 023 / 024 / 025 / 026 / 027 / 028 / 029 / 030 / 031 已有单条文件。
>
> 命名约定：文档文件名使用 `-` 分隔，序号保持三位；新增 ADR 必须追加到本表，并回写 `07-LOOM-DATA-CONTRACTS.md` §14。

| ADR | 决策 | 状态 | 摘要 |
| --- | --- | --- | --- |
| ADR-001 | 不内置默认 shader | Accepted | `MaterialDesc` 强制显式提供 `vertex_shader` / `fragment_shader`；没有 `solid_color()` |
| ADR-002 | `MeshData` 用值语义 + 布局描述 | Accepted | 原始字节 + `VertexLayout`，不引入继承/虚函数/对象树 |
| ADR-003 | 不解析 SPIR-V reflection | Accepted | descriptor 绑定完全依赖 `MaterialDesc` 显式声明，框架不补全 |
| ADR-004 | `ResourceView<T>` 与 `OwnedResource<T>` 分离 | Accepted | `RenderItem` 持有视图；所有者由使用者持有直到提交完成 |
| ADR-005 | `Material` 是可变绑定集 | Accepted | uniform/texture 通过 `setTexture` / `setUniform` 运行时更新，不重建管线 |
| ADR-006 | 深度附件归 `RenderGraph` | Accepted | `MaterialDesc::requires_depth` 仅提示 `Profile::Simple` 的默认 forward pass；自定义 pass 以 `create_depth` 为准 |
| ADR-007 | `DeletionQueue` 的 `retire_value` 显式化 | Accepted | `push(retire_value, deleter)`；无参 `push` 使用 `ResourceManager::currentRetireValue()`，胶水层每帧注入 |
| ADR-008 | `SubmitPolicy` 通过 `SubmitContext` 接收 items | Accepted | 策略只能访问 `CommandBuffer` / `FrameParams` / `FrameContext` / items，不得持有 `Renderer` |
| ADR-009 | `Window` 不向 `Renderer` 反向通知 resize | Accepted | `Window` 只更新尺寸；`Renderer` 在 `begin_frame` 主动检测并重建 swapchain |
| ADR-010 | `Material` 声明与值分离 | Accepted | `MaterialDesc` 声明 binding；`Material::bindings()` 返回已解析值快照 |
| ADR-011 | 暂缓 `RecordingPolicy` / `VisibilityPolicy` | Deferred | 可见性由 `CullPolicy` 承担；新增策略点前必须先证明现有 8 个策略无法组合 |
| ADR-012 | `BorrowedResource` / `SharedResource` 转 `ResourceView` | Accepted | `ResourceView<T>` 可从两种包装构造；视图不拥有底层对象；关闭 `08` G3 |
| ADR-013 | `ExternalSemaphore` 构造与 `ExternalSyncPolicy` 注入接口 | Accepted | `ExternalSemaphore::create(NativeSemaphoreHandle)`；`createExternalSyncPolicy(ExternalSemaphore&)` 只借用；关闭 `08` G4 |
| ADR-014 | 自定义图的 swapchain 输出声明 | Accepted | `PassBuilder::write_swapchain()`；每图恰好一个输出，零/多输出 `compile()` 失败；关闭 `08` G5（见 `ADR-014-graph-swapchain-output.md`） |
| ADR-015 | `submit_items()` 的 per-pass 材质覆盖 | Accepted | `submit_items(override_material)` + `SubmitContext::override_material`；items 不被改写；关闭 `08` G6（见 `ADR-015-submit-items-material-override.md`） |
| ADR-016 | 逐实例 `world_transform` 的 binding 约定 | Accepted | 材质在 `MaterialDesc::uniform_buffers` 声明逐 item binding（默认 1）；`SubmitPolicy` 每 item 写入 `world_transform`；关闭 `08` G1 |
| ADR-017 | `Material` 负责 pipeline 绑定，移除 `CommandBuffer::bind_pipeline` | Accepted | `bind_material` 同时绑定 pipeline 与 descriptor set；原生绑定走 `escape_hatch()`（见 `ADR-017-remove-bind-pipeline.md`） |
| ADR-018 | 公共方法命名采用 camelCase | Accepted | 成员函数 / 自由函数 camelCase；类型 PascalCase；变量与数据成员 snake_case（见 `ADR-018-naming-convention.md`、`09-LOOM-CODING-STYLE.md`） |
| ADR-019 | Pimpl 的使用范围 | Accepted | 长期门面/资源类用 `unique_ptr<Impl>`；值类型与每帧上下文不用 owning pimpl（见 `ADR-019-pimpl-usage.md`） |
| ADR-020 | 策略实现隐藏与工厂构造 | Accepted | 公开头文件只保留接口与 `create*Policy()`；内置实现放 `src/policy`（见 `ADR-020-policy-factory.md`） |
| ADR-021 | Mesh 暴露布局与 buffer 视图，SubmitPolicy 绑定网格 | Accepted | Mesh::vertexLayout / vertexBuffer / indexBuffer；layout-aware bindMaterial；见 ADR-021-mesh-buffer-layout-binding.md |
| ADR-022 | GPU-driven 剔除与 indirect 提交 | Accepted | compute 写逐 item indirect 命令；索引/非索引共用 5-uint 槽位；无 compute 时回退 CPU；见 ADR-022-gpu-driven-culling.md |
| ADR-023 | Texture / Buffer 保持单所有者 | Accepted | 图拥有资源；RefCount 策略保留但暂不接入图形资源；见 ADR-023-single-owner-texture-buffer.md |
| ADR-024 | 文字渲染采用 FreeType 运行时图集 | Accepted | 普通位图 + SDF；不采用 MSDF 离线管线；见 ADR-024-text-rendering-freetype.md |
| ADR-025 | CommandBuffer 能力拆分与显式失败 | Accepted | 核心录制接口保持纯虚；compute / indirect / query / secondary 通过可选能力接口暴露；删除静默空实现与默认 stride；见 ADR-025-command-buffer-capabilities.md |
| ADR-026 | 异步 transfer / compute 队列 | Accepted | 探测独立队列并回退 graphics；`submitAsync` + token 管理 staging/fence；见 ADR-026-async-queues.md |
| ADR-027 | Descriptor indexing 与 runtime sampler array | Accepted | runtime array + partially bound + 能力门控；不支持时回退单 descriptor；见 ADR-027-descriptor-indexing.md |
| ADR-028 | ABI 稳定性策略 | Accepted | pre-1.0 不承诺稳定 ABI；固定 published ABI 范围、支持矩阵、语义化版本与弃用/破坏流程；见 ADR-028-abi-stability-policy.md |
| ADR-029 | 多子通道 MSAA resolve | Accepted | `SubpassDesc` 增加 resolve 字段；legacy 多子通道用 RenderPass2 支持每 subpass 颜色/深度 resolve；见 ADR-029-msaa-multisubpass.md |
| ADR-030 | 跨帧资源读取 | Accepted | `PassBuilder::readCrossFrame` 参与屏障但不建立帧内生产者依赖，支持 TAA history；见 ADR-030-cross-frame-read.md |
| ADR-031 | 同步等待超时与错误上报 | Accepted | `SyncPolicy::waitForFrame` 返回 `Expected`，有界超时；超时/设备丢失上报错误并跳过帧；见 ADR-031-sync-wait-timeout.md |

------

## 变更流程

1. 提议：写清问题、备选方案、影响面（公开类型 / 兼容性矩阵 / 验收样本）。
2. 裁决：与 `01-LOOM-PHILOSOPHY.md` 的五条信念对照；冲突必须记录理由。
3. 落地：更新 `07-LOOM-DATA-CONTRACTS.md`、`06-LOOM-CHOICE-POINTS.md`、`04-LOOM-HELLOWORLD.md`，并在 `07-LOOM-DATA-CONTRACTS.md` §14 追加一行。
4. 验证：`python tools/doc_check/doc_check.py`（冻结门槛再加 `--frozen`）与样例编译必须通过。

## 命名

- 文档：`NN-LOOM-*.md`（连字符，两位序号）。
- ADR：`ADR-NNN-*.md`（连字符，三位序号）。
- 不使用下划线。
