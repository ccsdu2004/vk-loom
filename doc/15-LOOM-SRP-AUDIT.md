# Loom SRP 审计

> 状态：审计完成；文本、几何、导入接口重构与 `loom` 核心大文件拆分均已完成。后续只在出现新的职责混杂时再拆。
> 范围：`loom`、`loom-text`、`loom-importer`、`loom-geometry`。
> 目标：一个对象只承担一个稳定职责，一个函数只完成一个可命名的动作。

## 15.1 审计原则

- 解析、校验、数据转换、GPU 资源创建、绘制、I/O 不混在同一对象或函数。
- 避免 God object、God function、超长 `switch`、多输出参数、`bool + error&` 和半初始化状态。
- 拆分必须产生明确边界，不为拆而拆；公开契约优先保持行为稳定。
- 每步重构后运行 core/samples 测试与 `doc_check`。

## 15.2 总体结论

- `loom-text`：已完成接口重构，错误模型、atlas 生命周期、layout/options 重复已收敛。
- `loom-geometry`：已完成接口重构，选项校验、生成、variant 分发已分离。
- `loom-importer`：已增加格式检测与统一 mesh/texture 分发；公开头收敛为 `Import.h`，glTF 实现已按 accessor/loader/mesh/material/scene/skin 拆分。
- `loom`：核心 P0/P1 大文件拆分完成，职责边界已收敛；后续只在出现新的职责混杂时再拆。

## 15.3 模块发现

### loom-text

已处理：
- `FontAtlas` 仍负责字体加载、glyph 缓存与图集打包，但公开入口改为 `Expected`，加载失败不再产生半初始化对象。
- `TextRenderer` 不再保存裸 `FontAtlas*`；资源创建与 per-frame update/draw 边界更清晰。
- `TextLayout` / `TextMeshBuilder` 不再重复解释 layout options；缺失 glyph/size 有显式统计。
- 后续可继续拆分 `FontAtlas` 内部为 glyph cache 与 atlas packer，但不阻塞当前使用。

### loom-geometry

已处理：
- 选项校验、图元生成、统一分发已拆开。
- 扁平 `PrimitiveOptions` 已替换为 `PrimitiveSpec` variant。
- `makePrimitive` 单次 `std::visit` 分发，不再维护两份 `switch`。
- `QuadOptions` 独立，生成单格 quad，语义明确。
- 后续可按图元把 `Primitives.cpp` 拆成多个生成单元，但当前每个生成函数职责已单一。

### loom-importer

已处理：
- 新增格式检测与 `importMesh` / `importTexture` 分发入口。
- 纹理调用方不再需要区分 stb 格式与 KTX。
- 既有 `importObj` / `importGLTF` / `importGltfScene` / `importGltfSceneGraph` / `importSkinnedGLTF` 保留为底层入口。
- 公开头收敛为 `loom-importer/include/loom/import/Import.h`；`GltfImporter.cpp` 已拆为：
  - `GltfAccessor.cpp`：accessor / buffer view 读取
  - `GltfLoader.cpp`：文件加载、node transform、scene root
  - `GltfMeshBuilder.cpp`：mesh / primitive 构建
  - `GltfMaterialDecoder.cpp`：material / texture / sampler / image 解码
  - `GltfSceneImporter.cpp`：scene / scene graph 入口
  - `GltfImporter.cpp` / `GltfSkinnedImporter.cpp`：基础与蒙皮入口
  - 公共错误与校验仍由 `ImportError` / 各 builder 负责

### loom 核心

重点候选文件：

| 文件 | 当前混合职责 | 建议拆分 | 优先级 |
| --- | --- | --- | --- |
| `loom/src/device/VulkanContext.cpp` | instance/device、物理设备选择、队列、swapchain、debug、校验 | 设备创建、swapchain 管理、队列族选择、debug/validation 辅助 | P0 |
| `loom/src/Renderer.cpp` | 公共 facade、帧循环、资源创建转发、graph、policy、读回 | 保持 facade 薄层；抽帧驱动、资源门面、读回/查询辅助 | P0 |
| `loom/src/private/loom/internal/ResourceFactory.h` | descriptor pool、uniform arena、sampler、material GPU 数据 | descriptor 分配器、uniform 切片、sampler 缓存、material GPU 资源 | P0 |
| `loom/src/device/VulkanGraphBackend.cpp` | pass 执行、barrier、pipeline 绑定、subpass、动态/legacy 路径 | barrier 规划、pass 执行、subpass 管理、pipeline 绑定 | P1 |
| `loom/src/device/VulkanMaterial.cpp` | shader module、pipeline layout、descriptor、sampler、material 创建 | shader/pipeline 构建、descriptor 布局、sampler 转换 | P1 |
| `loom/src/device/VulkanCommandBuffer.cpp` | 绑定状态、draw/dispatch、query、secondary、动态状态 | 绑定状态、draw/dispatch 命令、query、secondary 录制 | P1 |
| `loom/src/resource/Material.cpp` | 材质状态、binding、uniform、descriptor 数据 | 材质状态与 binding 校验、descriptor 快照、uniform 数据 | P2 |
| `loom/src/resource/MeshData.cpp` | 校验、interleaved 组装、索引与 bounds | 校验、组装、bounds 辅助 | P2 |

## 15.4 拆分顺序

1. 先抽取纯函数/内部辅助，不改公开 API。
2. 再迁移资源所有权与状态，保持行为不变。
3. 最后调整公开 facade，避免一次改动跨多个层次。
4. 每步运行 `ctest -L core`、`ctest -L samples`、`doc_check --frozen`。
5. 不为降低文件行数而拆分无独立语义的代码。

## 15.5 完成标准

- 新增/迁移的对象有单一、可命名的职责。
- 函数不再同时做解析、校验、转换、上传和绘制。
- 失败路径统一为 `Expected` 或明确的错误类型，不产生半初始化对象。
- 测试与 sample 只通过公开契约使用库，不依赖内部实现细节。

## 15.6 当前状态

- 文本、几何、导入 facade 的接口重构已完成。
- `loom-importer` 公开头收敛为 `Import.h`，glTF 实现拆为 accessor/loader/mesh/material/scene/skin 单元。
- CPU-only CI 覆盖已加入。
- `ResourceFactory.h` 已拆出 `MeshGpuData.h` / `MaterialGpuData.h`，工厂头只保留工厂职责。
- `VulkanContextHelpers` 已从 `VulkanContext.cpp` 抽到独立辅助头。
- `VulkanContext` 的 buffer 创建/上传与 image 创建/上传已拆到 `VulkanContextBuffers.cpp` / `VulkanContextImages.cpp`。
- `VulkanContext` 进一步拆为 device / buffers / images / swapchain 四个单元，validation 回调独立到 `VulkanValidation.cpp`。
- `VulkanCommandBuffer` 已拆为 bindings / commands 两个单元。
- `VulkanMaterial` 的 SPIR-V、shader module、sampler 辅助已独立到 `VulkanMaterialHelpers.h`，descriptor layout/pool 已独立到 `VulkanMaterialDescriptors.cpp`。
- `Renderer` 已拆为 lifecycle、resources、frame、diagnostics，内部状态在 `RendererImpl.h`。
- `VulkanGraphBackend` 已拆为 helpers、resources、passes 三个单元。
- `loom/importer` 公开头与实现拆分完成。
- `Material.cpp` 的 desc 校验拆到 `MaterialValidation.cpp`。
- `MeshData.cpp` 的 builder 与 factory 拆到 `MeshDataBuilder.h` / `MeshDataFactory.cpp`。
- 新增合并 sample 的 postfx/model/pbr/reflection golden 视觉回归。
- 新增 `LoomTargets` 安装导出与 `tools/install_check` 外部 consumer 验证。
- `loom` 核心 P0/P1 大文件拆分完成；后续只在出现新职责混杂时再拆。

## 15.7 锁争用评估

- **`MaterialGpuData::bind_mutex`（每材质）**：仅在 `bindMaterial` 期间持有，覆盖 pipeline 获取、descriptor set 写入与 uniform 上传。它是**每材质**的锁（`shared_ptr<mutex>`），不同材质互不阻塞；只有在**多线程命令录制**且并发绑定**同一材质**时才争用。当前单线程录制下几乎无争用。结论：粒度合理，保留；若引入多线程录制，再考虑按材质/队列分片。
- **`VulkanPipelineCache::mutex_`（全局）**：`getOrCreate` 在持锁期间完成哈希查找，**缓存未命中时还在锁内执行 `vkCreate*Pipelines`**。首次使用每个 pipeline 时会串行化所有材质/线程的创建，并阻塞期间查找；命中路径持锁很短。
  - 缓解建议（按收益/成本）：① 加载阶段预创建/预热 pipeline（与"首帧前预热 forward pass"项一致），把创建移出帧内关键路径；② 若引入多线程录制，按 key 分片 pipeline cache 锁，或"锁外创建 + 锁内 double-check 去重"（需处理重复创建回收）。
  - 单线程录制下命中路径开销可接受，主要成本集中在冷启动/首次管线创建，属已知启动开销。
- 结论：`bind_mutex` 粒度合适；`pipeline cache` 全局锁是唯一显著争用点，集中在冷启动，优先用预热门控而非复杂分片改造。

## 15.8 启动耗时：Debug vs Release 对比

用 `LOOM_STARTUP_TIMING=1` 对 `hello_loom`（Debug 开验证层 / Release 关）实测（同一机器，多次取样）：

| 阶段 | Debug | Release |
| --- | --- | --- |
| validate | ~0.02ms | ~0.01ms |
| VulkanContext（驱动初始化） | ~330ms（首冷 ~970ms） | ~270–345ms |
| services+graph | ~1.1–1.5ms | ~0.4–0.7ms |
| total（`Renderer::create`） | ~330ms | ~280ms |
| 首帧（含管线创建/present） | ~780–820ms | ~680–800ms |

结论：

- `services+graph`（我方代码）Release 比 Debug 快约 2–3x，但绝对值很小；
- 启动总耗时**由驱动侧主导**：`VulkanContext` 初始化（高方差，首冷可达 ~1s）与首帧管线编译（~0.7–0.8s）在 Debug/Release 都占大部分；
- “Debug 验证层放大首次管线/描述符创建”确有影响但非主因；缩短启动应优先 **pipeline cache 持久化 + 预热**（已部分实现），而非仅依赖 Release。

## 15.9 Transient / Aliased Attachment 评估

两项相关但成本差异很大的优化；当前均有架构前置条件，暂不盲改（误判会静默破坏渲染）。

### 15.9.1 Transient attachment（usage 标志 / memoryless）

- 机制：为仅在本 pass 使用、内容不需跨 pass 保留的附件加
  `VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT`，支持时用
  `VK_MEMORY_PROPERTY_LAZILY_ALLOCATED`（仅 tile-based 移动端有实际内存收益；桌面基本 no-op）。
- 现状障碍：图资源在 `clear()` 前持久存在；`PassBuilder::read()` 同时用于**采样读取与深度读取**，
  `inputAttachment()` 也写入 `pass.reads`，因此无法可靠自动区分“仅附件”。误标为 transient
  会触发校验错误。
- 计划：需要一次**显式 opt-in**——在 `TextureDesc` 增加字段（或图级 flag）声明“仅附件”，由调用方
  负责；核心不自动推断。桌面作为提示、移动端才有收益。属于公开契约变更（需 ADR + ABI 基线更新）。

### 15.9.2 Aliased attachment（内存别名）

- 机制：对帧内生命周期不重叠的附件复用同一块 VMA 内存
  （`VMA_ALLOCATION_CREATE_CAN_ALIAS_BIT`），并在复用点插入 image alias barrier。
- 现状障碍：需要每资源“首/末使用 pass”的全局生命周期分析；图资源持久、跨帧重复使用；需改造
  VMA 分配与 `planBarriers` 并在 alias 点正确同步。属于较大的渲染图/后端改造。
- 计划（若要做）：① 在 `prepareRenderInfo`/`planBarriers` 计算每资源 first/last pass；② 按
  (size, format, usage) 分桶，为生命周期不重叠的资源分配同一 alias block；③ 在首个 writing
  pass 前用 `UNDEFINED` 初始布局并做 aliased-memory 依赖；④ 补 contract/golden 验证。

**结论**：两项都依赖“仅附件/生命周期”的显式契约或图级分析；当前架构下可靠落地需要一次契约级设计
（opt-in 字段 + VMA alias + 屏障）与较大后端改造。先记录设计，待明确 opt-in 契约后再实现，避免静默
破坏渲染。
