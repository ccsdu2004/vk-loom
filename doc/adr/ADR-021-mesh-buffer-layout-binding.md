# ADR-021：Mesh 暴露布局与 buffer 视图，SubmitPolicy 绑定网格

| 状态 | Accepted（2026-11-02） |
| --- | --- |
| 关闭 | Hello World 绘制链路缺少“材质管线 ↔ Mesh 顶点布局”的公开关联入口 |
| 决策 | `Mesh` 新增 `vertexLayout()` / `vertexBuffer()` / `indexBuffer()`；`CommandBuffer` 新增 layout-aware 的 `bindMaterial` 重载；`SubmitPolicy` 在材质绑定前绑定 mesh buffer |
| 影响 | `07` §3.3 / §4.5 / §10 / §14；`06` §2.3；`09` §4 |

## 1. 背景

`Material` 的 graphics pipeline 需要与 mesh 的顶点输入布局匹配，但 `MaterialDesc` 不包含 `VertexLayout`，`Material::pipeline()` 也不接收布局参数。此前公开 API 中没有任何入口能把某个 `RenderItem` 的 mesh 布局传给材质绑定路径。

同时，`SubmitPolicy` 只调用 `bindMaterial` 和 draw，没有绑定 mesh 的 vertex/index buffer；`CommandBuffer` 也无法从 `MeshHandle` 取得原生 buffer。

## 2. 问题

- pipeline 的 vertex input 依赖 `MeshData::layout`，但 `Material` 创建时看不到它。
- `SubmitPolicy` 需要同时处理 mesh 与 material，但公开接口只给了 material 绑定入口。
- 如果不暴露 mesh 布局，后端只能在 `CommandBuffer` 内部猜测或依赖未声明的约定。
- 直接公开 `VkBuffer` 违反 R5；需要保持 `BufferHandle` 抽象。

## 3. 备选方案

| 方案 | 做法 | 结论 |
| --- | --- | --- |
| **A（采纳）** | `Mesh` 暴露布局与 buffer 视图；`CommandBuffer` 增加 layout-aware 的 `bindMaterial` 重载 | 明确、类型安全，不暴露 Vulkan 类型 |
| B | 使用固定的顶点输入约定 | 限制使用者布局，否决 |
| C | 让 `Material` 持有 `VertexLayout` | 同一材质无法复用于不同布局，且改变 `MaterialDesc` 契约 |
| D | 只通过 `escapeHatch()` 绑定 | 把高层安全路径推回使用者，违反默认值有主见 |

## 4. 决策

公开 API 增加：

```cpp
class Mesh {
public:
    const VertexLayout& vertexLayout() const noexcept;
    BufferHandle vertexBuffer() const noexcept;
    BufferHandle indexBuffer() const noexcept;
};

class CommandBuffer {
public:
    virtual void bindMaterial(MaterialHandle material,
                              const VertexLayout& layout);
};
```

- `Mesh::vertexBuffer()` / `indexBuffer()` 返回 `BufferHandle` 视图，底层仍是内部 `Buffer`，不暴露 `VkBuffer` / `VkDeviceMemory`。
- `CommandBuffer::bindMaterial(material, layout)` 的默认实现转发到 `bindMaterial(material)`，不破坏自定义后端与测试 fake。
- `SubmitPolicy` 在每次 draw 前依次绑定 mesh 的 vertex/index buffer，再调用 layout-aware 的 `bindMaterial`。
- 内置 `VulkanCommandBuffer` 从 `BufferHandle` 取原生 `VkBuffer` 并执行 `vkCmdBindVertexBuffers` / `vkCmdBindIndexBuffer`。

## 5. 契约

- `vertexLayout()` 返回创建 Mesh 时的 `MeshData::layout`；空 Mesh 返回空布局。
- `vertexBuffer()` / `indexBuffer()` 在对应 GPU buffer 不存在时返回空视图。
- buffer 视图的所有者是 `Mesh`；`Mesh` 销毁后视图失效。
- `bindMaterial(material, layout)` 的 layout 只在本次绑定内有效，后端不得跨帧保存引用。
- 默认 `bindMaterial(material, layout)` 必须等价于 `bindMaterial(material)`；后端可选择忽略 layout。
- `SubmitPolicy` 绑定的 vertex buffer binding 固定为 0；索引类型为 `uint32_t`。
- 本 ADR 不改变 `MaterialDesc`、`RenderItem` 或 `Pipeline` 的公开字段。

## 6. 影响

| 维度 | 影响 |
| --- | --- |
| 公开类型 | `Mesh` 增加三个查询方法；`CommandBuffer` 增加一个非纯虚重载；不新增公开类型 |
| 兼容性 | 源码兼容；现有 `CommandBuffer` 实现无需修改 |
| 验收样本 | Hello World 默认 forward pass 可在 SubmitPolicy 中绑定 mesh buffer |
| 文档回写 | `07` §3.3 / §4.5 / §10 / §14；`06` §2.3；`09` §4 |

## 7. 与五条信念的对照

- **场景是数据，渲染是工作图**：布局属于 mesh 数据，绑定属于提交策略。
- **给选择，不给决定**：后端可以忽略 layout 重载；需要时再实现按布局缓存 pipeline。
- **默认值有主见，逃生舱必须存**：默认重载保持旧行为；原生控制仍走 `escapeHatch()`。
- **契约先于实现**：buffer 视图所有权与失效规则写入契约。
- **可调试性是架构的一部分**：提交策略显式绑定 mesh buffer，验证层能定位布局不匹配。

## 8. 验收

- `Renderer.MeshUploadsVertexBuffer` / `Renderer.MeshUploadsIndexedBuffers`：验证 `Mesh` 的布局与 buffer 视图。
- `SubmitPolicy.BindsMeshBuffersAndVertexLayout`：验证 SubmitPolicy 先绑定 vertex/index buffer，并把布局传给材质绑定。
- 现有 `SubmitPolicyContract` 与 `RenderGraphContract` 的 fake 不需要实现新虚函数，保持源码兼容。
