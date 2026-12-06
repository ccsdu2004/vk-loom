# 07. Loom 核心数据契约

> 本文档定义 Loom 框架中**所有跨模块共享的数据类型、所有权语义、门面接口与策略契约**。它是头文件写作的唯一依据：**任何公开 API 的参数或返回值，必须能在本文档中找到定义。**
>
> 与 `05-LOOM-ARCHITECTURE.md`（分层与依赖规则）、`06-LOOM-CHOICE-POINTS.md`（策略与兼容性矩阵）、`01-LOOM-PHILOSOPHY.md`（设计原则）配套使用。与 `04-LOOM-HELLOWORLD.md` 的关系：Hello World 是本文档的**验收样本**，它使用的每个 API 都必须在本文档中有定义。

------

## 0. 文档约定

### 0.1 契约的可测试性

本文档中的每条契约条款，必须满足两个条件之一：

- 能对应到 `test/contract/*.h` 中的一个 `TEST()`；
- 能在编译期被类型系统或 `static_assert` 检查。

**不可测试的"契约"不是契约，是建议。** 写作时如果发现某条契约无法测试，说明表述太模糊，应重写或删除。无法机械测试但必须保留的条目，必须在 §5.1 的“例外”中显式登记。

### 0.2 类型分类

| 类别           | 特征                                         | 例子                                                       |
| -------------- | -------------------------------------------- | ---------------------------------------------------------- |
| **数据契约**   | 值语义、POD-like、可直接 `memcpy` / move     | `MeshData` / `RenderItem` / `MaterialDesc` / `FrameParams` |
| **句柄契约**   | 强类型、不可拷贝、可移动、引用框架资源       | `MeshOwner` / `MaterialOwner` / `OwnedResource<T>`         |
| **引用契约**   | 强类型、可拷贝、不拥有、生命周期由所有者保证 | `ResourceView<T>` / `MeshHandle` / `TextureHandle`         |
| **门面契约**   | 有状态、生命周期长、持有资源                 | `Renderer` / `App` / `Window`                              |
| **策略契约**   | 纯虚接口、可替换、有契约测试                 | `SyncPolicy` / `LifetimePolicy` / `SubmitPolicy`           |
| **上下文契约** | 帧内或调用内有效、不得跨生命周期持有         | `FrameContext` / `SubmitContext` / `PassBuilder`           |

**原则**：**数据用值语义，行为用多态**（ADR-002）。数据契约不引入虚函数，策略契约不承载数据。

### 0.3 ADR 引用

本文档中标注 `[ADR-xxx]` 的决策，摘要与状态见 `adr/README.md`（001–013、016 的单条文件待拆分；014 / 015 / 017 / 018 / 019 已有单条文件）。当前相关 ADR：

- `ADR-001`：不内置默认 shader，`MaterialDesc` 强制显式提供
- `ADR-002`：`MeshData` 用值语义 + 布局描述，不用继承
- `ADR-003`：不解析 SPIR-V reflection，descriptor 绑定完全依赖显式声明
- `ADR-004`：`ResourceView<T>` 与 `OwnedResource<T>` 分离，`RenderItem` 持有视图而非所有者
- `ADR-005`：`Material` 是可变绑定集，uniform/texture 数据通过运行时接口提供
- `ADR-006`：深度附件归 `RenderGraph` 所有，`MaterialDesc::requires_depth` 仅作为默认 forward pass 的提示
- `ADR-007`：`DeletionQueue` 的 retire_value 显式化，胶水层每帧注入 `currentRetireValue`
- `ADR-008`：`SubmitPolicy` 通过 `SubmitContext` 接收本帧 items，策略不得访问 `Renderer`
- `ADR-009`：`Window` 不向 `Renderer` 反向通知 resize，`Renderer` 在 `begin_frame` 主动检测
- `ADR-010`：`Material` 的声明式描述来自 `MaterialDesc`，运行时值通过 `set_*` 写入、`bindings()` 读取
- `ADR-011`：`RecordingPolicy` / `VisibilityPolicy` 暂缓，可见性由 `CullPolicy` 承担
- `ADR-012`：`ResourceView<T>` 可从 `BorrowedResource<T>` / `SharedResource<T>` 构造（Accepted，关闭 `08` G3）
- `ADR-013`：`ExternalSemaphore::create` + `createExternalSyncPolicy(ExternalSemaphore&)`（Accepted，关闭 `08` G4）
- `ADR-014`：`PassBuilder::writeSwapchain()` 声明当前帧的 swapchain 输出（Accepted，关闭 `08` G5）
- `ADR-015`：`submitItems(override_material)` 的 per-pass 材质覆盖（Accepted，关闭 `08` G6）
- `ADR-016`：逐实例 `world_transform` 的 binding 约定（Accepted，关闭 `08` G1）
- `ADR-017`：`bindMaterial` 同时绑定 pipeline 与 descriptor，移除 `bindPipeline`（Accepted）
- `ADR-018`：成员函数 / 自由函数使用 camelCase，类型 PascalCase，变量与数据成员 snake_case（Accepted）
- `ADR-019`：长期门面 / 资源类使用 pimpl，值类型与每帧上下文不使用 owning pimpl（Accepted）

### 0.4 数据流概览

本文档定义的所有类型，按数据流向串联如下。**读文档前先读这张图，能避免"这些类型之间怎么用"的困惑。**


```
[用户输入]
  MeshData ──────────────┐
                          │
                          ▼
              Renderer::create_mesh(MeshData)
                          │
                          ▼
                    MeshOwner (OwnedResource<Mesh>)
                          │
                          │ 使用者持有，生命周期由使用者保证
                          ▼
                    MeshHandle (ResourceView<Mesh>)
                          │
                          │ 填充到 RenderItem
                          ▼
                ┌─────────────────────────┐
                │  RenderItem {           │
                │    mesh: MeshHandle     │
                │    material: MaterialHandle │
                │    world_transform      │
                │    bounds               │
                │    ...                  │
                │  }                      │
                └─────────────────────────┘
                          │
                          │ Renderer::submit(items)
                          ▼
              SubmitPolicy (策略) + RenderGraph
                          │
                          ▼
              [GPU 命令录制 → vkCmdDraw]
```



**三句话概括**：

1. `MeshData` / `MaterialDesc` 是**值语义的输入数据**，由使用者构造，交给 `Renderer::create_*`。
2. `Renderer::create_*` 返回 `OwnedResource<T>`（所有者），使用者可以从中派生 `ResourceView<T>`（引用）。**所有者保证生命周期，引用只是句柄。**
3. `RenderItem` 持有 `ResourceView<T>`，因为它是可拷贝的值；所有者不由 `RenderItem` 持有，由使用者保证活到提交完成。

### 0.5 ABI 边界与稳定性

> 本节是 ABI 契约的入口；权威定义、支持矩阵、验证门槛与版本流程见 `17-LOOM-ABI-POLICY.md`。本文件只在数据契约层面标出边界，不重复定义流程。

- **当前阶段**：pre-1.0，**不承诺稳定 ABI**。公开头文件可以发生破坏性变更，但每次变更必须回写本文档、走 ADR、更新 `04-LOOM-HELLOWORLD.md` 验收样本（与 `02-LOOM-NON-GOALS.md` §8 一致）。
- **published ABI 范围**：核心 `loom` 与已发布辅助库（`loom-geometry`、`loom-text`、`loom-input`、`loom-animation`、`loom-scene`、`loom-effex`、`loom-manipulator`、`loom-importer`）。以下**不在**范围内：`loom-ui`、`loom-world`、`loom-field`（设计稿）、`loom-prototype-shaders`（实验便利层）、samples、tests、golden 资产与 `src/private` 内部头文件。
- **公开类形态**：长期门面 / 资源类遵循 ADR-019（pimpl / 不透明句柄）；公开值类型的布局由 `test/abi/AbiContract.cpp` 在编译期冻结。给已导出的类新增数据成员视为 ABI 破坏。
- **版本语义**：`MAJOR` = ABI 破坏；`MINOR` = 兼容新增与行为变更；`PATCH` = 兼容修复。弃用至少保留一个 minor 周期。
- **验证门槛**：`abi_contract_layout`、`abi_toolchain_matrix`、`abi_exports*`、`abi_consumer_smoke` 以及 Debug/Release 构建为硬门槛（见 `17` §4）。

------

## 1. 数据契约：几何与网格

### 1.1 `VertexFormat`


```
namespace loom {

enum class VertexFormat : uint8_t {
    FLOAT1, FLOAT2, FLOAT3, FLOAT4,
    UNORM8_1, UNORM8_2, UNORM8_4,
    UNORM16_1, UNORM16_2, UNORM16_4,
    SNORM8_1, SNORM8_2, SNORM8_4,
    UINT8_1, UINT8_2, UINT8_4,
    UINT16_1, UINT16_2, UINT16_4,
    UINT32_1, UINT32_2, UINT32_3, UINT32_4,
    UINT10_10_10_2,
};

} // namespace loom
```



**契约**：

- 每个枚举值对应一个明确的 `VkFormat` 映射（映射表在实现内部，不在公开头文件）。
- 映射表必须在 `compile_all.cpp` 里被 `static_assert` 检查完整性——**新增枚举值时必须同时补映射，否则编译失败**。
- 框架提供 `uint32_t formatSize(VertexFormat)` 工具函数，返回该格式的字节数。

### 1.2 `VertexAttribute` / `VertexLayout` / `VertexInputRate`


```
namespace loom {

struct VertexAttribute {
    uint32_t     location;
    VertexFormat format;
    uint32_t     offset;
};

enum class VertexInputRate : uint8_t {
    PerVertex,
    PerInstance,
};

struct VertexLayout {
    uint32_t                       stride;
    std::vector<VertexAttribute>   attributes;
    VertexInputRate                input_rate = VertexInputRate::PerVertex;
};

} // namespace loom
```



**契约**：

- `attributes` 非空。
- `attributes` 内每个 `offset + formatSize(format) <= stride`。
- `location` 唯一。
- 违反上述任一条，`create_mesh` 返回 `InvalidMeshLayout` 错误（不崩溃）。

### 1.3 `BoundingBox`


```
namespace loom {

struct BoundingBox {
    glm::vec3 min;
    glm::vec3 max;

    bool isValid() const noexcept;   // min <= max，且非 NaN

    // 空输入返回空盒
    static BoundingBox fromPositions(std::span<const glm::vec3> positions);
};

// 工具函数：将 local bounds 变换到世界空间，重新计算 AABB
// （变换 8 个角点后重新取 min/max，不是简单的角点变换）
BoundingBox transformBounds(const BoundingBox& local, const glm::mat4& transform);

} // namespace loom
```



**契约**：

- 默认构造为"空盒"：`min = +inf`, `max = -inf`，`isValid() == false`。
- `BoundingBox::fromPositions(span)` 对空输入返回空盒。
- `transformBounds(local, transform)` 对空盒输入返回空盒。
- **`transformBounds` 重新计算 AABB**：变换 8 个角点，取新的 min/max。AABB 经变换后不再是 AABB，必须重新计算。

### 1.4 `MeshData`


```
namespace loom {

struct MeshData {
    std::vector<std::byte>   vertex_data;
    std::vector<uint32_t>    indices;
    VertexLayout             layout;
    BoundingBox              local_bounds;

    Expected<void, Error> validate() const;
};

} // namespace loom
```



**契约**：

- `vertex_data.size() % layout.stride == 0`。
- `layout.attributes` 非空。
- `indices` 非空时，每个 `indices[i] < vertex_count`。
- `local_bounds` 与 `vertex_data` 的包围盒一致（浮点误差内）。
- **`MeshData` 是值语义**：可拷贝、可移动，无任何指针指向 GPU 资源。

**为什么用 `std::byte` 而非 `std::vector<char>`**：`std::byte` 明确表达"这是原始字节，不是字符"，避免误用字符串 API。

### 1.5 `mesh_data::from_*` 便捷构造函数


```
namespace loom::mesh_data {

MeshData fromPositions(std::span<const glm::vec3> positions);

MeshData fromPositionsNormals(std::span<const glm::vec3> positions,
                                std::span<const glm::vec3> normals);

MeshData fromPositionsTexcoords(std::span<const glm::vec3> positions,
                                  std::span<const glm::vec2> texcoords);

MeshData fromPositionsNormalsTexcoords(std::span<const glm::vec3> positions,
                                          std::span<const glm::vec3> normals,
                                          std::span<const glm::vec2> texcoords);

template<typename V>
MeshData fromInterleaved(std::span<const V> vertices, VertexLayout layout);

template<typename V>
MeshData fromInterleavedIndexed(std::span<const V> vertices,
                                  std::span<const uint32_t> indices,
                                  VertexLayout layout);

} // namespace loom::mesh_data
```



**契约**：

- 所有 `from_*` 返回的 `MeshData` 必须通过 `MeshData::validate()`。
- `fromInterleaved<V>` 的行为取决于 `sizeof(V)` 与 `layout.stride` 的关系：

| 条件                         | 行为                                                  |
| ---------------------------- | ----------------------------------------------------- |
| `sizeof(V) == layout.stride` | 一次 `memcpy`，零拷贝语义                             |
| `sizeof(V) < layout.stride`  | 逐元素拷贝，尾部零填充            |
| `sizeof(V) > layout.stride`  | **返回空 `MeshData`**（视为非法输入） |

- 输入数组长度不一致时（如 `positions.size() != normals.size()`），返回空 `MeshData`。
- **例外说明**：`mesh_data::from_*` 是纯值构造工具，失败返回空 `MeshData`，**不返回 `Expected`**；`mesh_data::tryFrom_*` 提供 `Expected`。`loom::geometry` 图元工厂不在此例外内：它们统一返回 `Expected<MeshData, GeometryError>`（见 §1.6）。

### 1.6 `loom::geometry`

图元生成已从核心库析出到 `loom-geometry` 辅助库；核心只保留 `MeshData` 输入契约。公开头文件为 `<loom_ext/geometry/Primitives.h>`；旧的 `<loom/builtin/Meshes.h>` 仅保留命名空间别名，不提供旧函数入口。

```
namespace loom::geometry {

enum class GeometryErrorCode : uint8_t { /* field-specific */ };

struct GeometryError {
    GeometryErrorCode code;
    std::string        message;
};

struct TriangleOptions { bool with_normals = true; bool with_texcoords = true; };
struct QuadOptions { float width = 1.0f; float depth = 1.0f; bool with_normals = true; bool with_texcoords = true; };
struct CubeOptions { float size = 1.0f; bool with_normals = true; bool with_texcoords = true; };
struct PlaneOptions { float width = 1.0f; float depth = 1.0f; uint32_t segments_x = 1; uint32_t segments_z = 1; bool with_normals = true; bool with_texcoords = true; };
struct CircleOptions { float radius = 0.5f; uint32_t segments = 32; bool with_normals = true; bool with_texcoords = true; };
struct EllipseOptions { float radius_x = 0.5f; float radius_z = 0.5f; uint32_t segments = 32; bool with_normals = true; bool with_texcoords = true; };
struct SphereOptions { float radius = 0.5f; uint32_t segments = 32; uint32_t rings = 16; bool with_normals = true; bool with_texcoords = true; };
struct CylinderOptions { float radius = 0.5f; float height = 1.0f; uint32_t segments = 32; bool caps = true; bool with_normals = true; bool with_texcoords = true; };
struct ConeOptions { float radius = 0.5f; float height = 1.0f; uint32_t segments = 32; bool caps = true; bool with_normals = true; bool with_texcoords = true; };
struct TorusOptions { float major_radius = 0.5f; float minor_radius = 0.2f; uint32_t major_segments = 48; uint32_t minor_segments = 24; bool with_normals = true; bool with_texcoords = true; };

Expected<MeshData, GeometryError> makeTriangle(const TriangleOptions&);
Expected<MeshData, GeometryError> makeQuad(const QuadOptions&);
Expected<MeshData, GeometryError> makeCube(const CubeOptions&);
Expected<MeshData, GeometryError> makePlane(const PlaneOptions&);
Expected<MeshData, GeometryError> makeCircle(const CircleOptions&);
Expected<MeshData, GeometryError> makeEllipse(const EllipseOptions&);
Expected<MeshData, GeometryError> makeSphere(const SphereOptions&);
Expected<MeshData, GeometryError> makeCylinder(const CylinderOptions&);
Expected<MeshData, GeometryError> makeCone(const ConeOptions&);
Expected<MeshData, GeometryError> makeTorus(const TorusOptions&);

enum class PrimitiveType : uint8_t {
    Triangle, Quad, Cube, Plane, Circle, Ellipse, Sphere, Cylinder, Cone, Torus,
};

using PrimitiveSpec = std::variant<TriangleOptions, QuadOptions, CubeOptions,
                                   PlaneOptions, CircleOptions, EllipseOptions,
                                   SphereOptions, CylinderOptions, ConeOptions,
                                   TorusOptions>;

PrimitiveType primitiveType(const PrimitiveSpec& spec);
Expected<MeshData, GeometryError> makePrimitive(const PrimitiveSpec& spec);

} // namespace loom::geometry
```

**契约**：

- 所有 `make*` 统一返回 `Expected<MeshData, GeometryError>`；非法字段返回具体 `GeometryErrorCode` 与字段名消息。
- `makeTriangle` / `makeCube` 等必须显式传入 options；不再提供无 options 的 `triangle()` / `cube()` 或 `tryMake*` 双轨入口。
- `makePrimitive` 通过 `std::visit` 对 `PrimitiveSpec` 单次分发；`primitiveType(spec)` 返回 variant 对应的 `PrimitiveType`。
- `QuadOptions` 独立于 `PlaneOptions`，没有 segments；`makeQuad` 恒为 4 顶点、6 索引的单格。
- 各图元默认输出 `position(0)` / `normal(1)` / `texcoord(2)` 布局，带索引；`with_normals` / `with_texcoords` 可按需裁剪属性。
- `builtin::` 命名空间只提供示例/测试友好的基础几何，不替代完整资源导入；复杂资产仍走 `loom-importer`。

### 1.7 `importObj`

```
namespace loom {

struct ObjImportOptions {
    bool triangulate = true;
    bool import_texcoords = false;
};

Expected<MeshData, Error> importObj(
    const std::string& path, const ObjImportOptions& options = {});

} // namespace loom
```

**契约**：

- 文件不存在或无法打开时返回 `MeshFileNotFound`；解析失败、几何为空或 `MeshData::validate` 失败时返回 `MeshImportFailed`。
- 默认 `triangulate = true`；为 `false` 时遇到非三角面返回 `MeshImportFailed`。
- 输出为索引网格：位置在 `location 0`（`FLOAT3`），法线在 `location 1`（`FLOAT3`）。OBJ 缺失法线时使用 `(0, 0, 1)` 回退。
- `import_texcoords = true` 时额外输出 `location 2`（`FLOAT2`）UV；缺失 `vt` 时 UV 为 `(0, 0)`。默认 `false`，保持 position+normal 布局向后兼容。
- 顶点按 `(vertex_index, normal_index[, texcoord_index])` 去重；`local_bounds` 由顶点位置计算。
- 不修改 OBJ 源文件；不解析材质（`.mtl` 不影响输出）。

### 1.8 `importGLTF`

```
namespace loom {

struct GltfImportOptions {
    bool import_texcoords = false;
    bool apply_node_transforms = true;
};

Expected<MeshData, Error> importGLTF(
    const std::string& path, const GltfImportOptions& options = {});

} // namespace loom
```

**契约**：

- 支持 `.glb` 与 `.gltf`；文件不存在返回 `MeshFileNotFound`，解析失败返回 `MeshImportFailed`。
- 导入默认场景中所有节点的 mesh primitive，并合并为一个索引网格；只支持 `TRIANGLES`，其他 mode 返回 `NotImplemented`。
- `apply_node_transforms = true` 时按节点 TRS / matrix 合成世界变换并应用到位置与法线；法线使用逆转置矩阵。
- 输出位置 `location 0`（`FLOAT3`）、法线 `location 1`（`FLOAT3`）；缺失法线使用 `(0, 0, 1)`。
- `import_texcoords = true` 时额外输出 `location 2`（`FLOAT2`）UV；缺失 `TEXCOORD_0` 回退 `(0, 0)`。
- 不支持稀疏 accessor、非三角 primitive、蒙皮、动画、材质与图像；这些数据被忽略或返回错误。

### 1.9 `importTexture`


```
namespace loom {

struct TextureImage {
    TextureDesc            desc;
    std::vector<std::byte> pixels;  // RGBA8, tightly packed
};

Expected<TextureImage, Error> importTexture(const std::string& path);

} // namespace loom
```

**契约**：

- 统一入口：优先按内容 magic 检测 KTX，命中时内部转交 `importKTX`；普通图片（PNG/JPEG/BMP/TGA/PPM 等）由 stb_image 解码。调用方不需要区分 `importTexture` / `importKTX`。
- 文件不存在或无法打开时返回 `TextureFileNotFound`；解码失败返回 `TextureImportFailed`。
- 普通图片输出固定为 `RGBA8_SRGB`、`mip_levels = 1`、`array_layers = 1`；`pixels` 紧排布，大小为 `width * height * 4`。
- KTX 输入保留其 `RGBA8_UNORM` / `RGBA8_SRGB`、`mip_levels` 与 `array_layers`，每个数组层按 `width * height * 4` 紧排布。`importKTX` 仍作为底层入口保留。
- 结果可直接传给 `Renderer::createTexture(desc, pixels)`，不涉及 GPU 资源所有权。

### 1.10 `importSkinnedGLTF`

```
namespace loom {

struct SkinnedGltfNode {
    int parent = -1;
    glm::vec3 translation{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 scale{1.0f};
    bool has_matrix = false;
    glm::mat4 matrix{1.0f};
};

struct SkinnedGltfSampler {
    int node = -1;
    SkinnedGltfPath path;
    bool step = false;
    std::vector<float> times;
    std::vector<glm::vec4> values;
};

struct SkinnedGltfAnimation {
    std::string name;
    float duration = 0.0f;
    std::vector<SkinnedGltfSampler> samplers;
};

struct SkinnedGltfData {
    MeshData mesh;
    std::vector<SkinnedGltfNode> nodes;
    std::vector<int> joints;
    std::vector<glm::mat4> inverse_bind_matrices;
    std::vector<SkinnedGltfAnimation> animations;
    glm::vec4 base_color_factor;
    TextureImage base_color_texture;
    bool has_base_color_texture;
};

Expected<SkinnedGltfData, Error> importSkinnedGLTF(
    const std::string& path);

} // namespace loom
```

**契约**：

- 只读取默认场景中第一个带 `skin` 的 mesh primitive；只支持 `TRIANGLES`，缺失 `POSITION` / `JOINTS_0` / `WEIGHTS_0` 返回 `MeshImportFailed`。
- `mesh` 固定布局：`position(0)` / `normal(1)` / `texcoord(2)` / `joints(3, UINT8_4)` / `weights(4, FLOAT4)`；缺失 normal / UV 时分别回退 `(0,0,1)` / `(0,0)`。
- `nodes` 保存节点父索引与基础 TRS / matrix；动画只支持 `TRANSLATION` / `ROTATION` / `SCALE` 的 `LINEAR` / `STEP`，`CUBICSPLINE` 跳过。
- `joints` / `inverse_bind_matrices` 来自 skin；缺少 inverse bind 时使用单位矩阵。
- `base_color_factor` / `base_color_texture` 读取标准 `baseColorTexture` 或 `KHR_materials_pbrSpecularGlossiness.diffuseTexture`；内嵌 PNG 用 stb_image 解码为 `RGBA8_SRGB`。无纹理时 `has_base_color_texture == false`。
- 不读取 normal / occlusion / metallic-roughness / morph target；蒙皮与动画采样由使用方完成。

### 1.11 `importGltfScene`

```
namespace loom {

struct GltfSceneData {
    MeshData                   mesh;
    std::vector<GltfPrimitive> primitives;
    std::vector<GltfMaterial>  materials;
    std::vector<GltfTexture>   textures;
    std::vector<SamplerDesc>   samplers;
    std::vector<GltfImage>     images;
};

Expected<GltfSceneData, Error> importGltfScene(const std::string& path);

} // namespace loom
```

**契约**：

- 导入默认场景，应用节点世界变换；文件不存在返回 `MeshFileNotFound`，解析失败、空几何或 `MeshData::validate` 失败返回 `MeshImportFailed`。
- `mesh` 固定布局：`position(0)` / `normal(1)` / `texcoord(2)` / `tangent(3, FLOAT4)`；缺失 normal / UV / tangent 时分别回退 `(0,0,1)` / `(0,0)` / `(1,0,0,1)`。
- `primitives` 保留每个 primitive 的 `first_index` / `index_count` / `material`，供示例按材质分段绘制；只支持 `TRIANGLES`。
- `materials` 读取 metallic-roughness 的 factor 与 base color / metallic-roughness / normal / occlusion / emissive texture info，并读取 `KHR_materials_pbrSpecularGlossiness` 的 diffuse / specular-glossiness 作为回退；保留 alpha mode / cutoff / double-sided。
- `textures` / `samplers` 保留 image / sampler 索引；sampler 映射为 `SamplerDesc`。`images` 将内嵌 bufferView、相对 URI 与 base64 data URI 解码为 RGBA8。
- 不支持稀疏 accessor、非三角 primitive、蒙皮、动画与 morph target。

### 1.12 `importGltfSceneGraph`

```
namespace loom {

struct GltfNode {
    std::string name;
    int parent = -1;
    int mesh = -1;
    glm::mat4 local_transform{1.0f};
    std::vector<int> children;
};

struct GltfNodeMesh {
    MeshData mesh;  // Local space.
    std::vector<GltfPrimitive> primitives;
};

struct GltfSceneGraphData {
    std::vector<GltfNodeMesh> meshes;
    std::vector<GltfNode> nodes;
    std::vector<int> roots;
    std::vector<GltfMaterial> materials;
    std::vector<GltfTexture> textures;
    std::vector<SamplerDesc> samplers;
    std::vector<GltfImage> images;
};

Expected<GltfSceneGraphData, Error> importGltfSceneGraph(
    const std::string& path);

} // namespace loom
```

**契约**：

- 与 `importGltfScene` 共享材质 / 纹理 / sampler / image 导入，但保留节点层级与局部变换，不对节点 mesh 应用世界变换。
- `nodes` 对应 glTF 节点顺序，`parent` / `children` 描述层级；`roots` 来自默认场景。
- `meshes` 每个元素保存一个 glTF mesh 的局部空间 `MeshData`（position/normal/texcoord）与 primitive 区间；节点通过 `GltfNode::mesh` 引用。
- 调用方递归计算世界变换：`world = parent_world * local_transform`；动画节点变换由调用方叠加。
- 文件不存在返回 `MeshFileNotFound`；解析失败、非三角 primitive 或空几何返回 `MeshImportFailed` / `NotImplemented`。

### 1.13 统一导入 facade

```
namespace loom {

enum class ImportFormat : uint8_t {
    Unknown, Obj, Gltf, Glb, Png, Jpeg, Bmp, Tga, Ppm, Ktx,
};

ImportFormat detectImportFormat(std::string_view path);

struct MeshImportOptions {
    bool triangulate = true;
    bool import_texcoords = false;
    bool apply_node_transforms = true;
};

Expected<MeshData, ImportError> importMesh(
    std::string_view path, const MeshImportOptions& options = {});

} // namespace loom
```

**契约**：

- `detectImportFormat` 优先读取内容 magic：GLB `glTF`、KTX `«KTX 11»` / `«KTX 20»`、PNG、JPEG、BMP、TGA（footer / header）、PPM（`P1`–`P6`），以及文本 glTF JSON 启发式（`"asset"` + `"version"`）。
- 内容无法判定时回退到大小写不敏感的扩展名（`.obj`、`.gltf`、`.glb`、`.png`、`.jpg` / `.jpeg`、`.bmp`、`.tga`、`.ppm`、`.ktx` / `.ktx2` 等）；都无法判定返回 `Unknown`。
- magic 与扩展名冲突时以 magic 为准，例如把 GLB 内容改名为 `.png` 仍识别为 `Glb`，`importMesh` 仍按 GLB 导入。
- `importMesh` 只分发 OBJ / glTF / GLB，并把 `MeshImportOptions` 映射到 `ObjImportOptions` / `GltfImportOptions`：`triangulate` 仅影响 OBJ；`import_texcoords` 与 `apply_node_transforms` 映射到 glTF。非网格格式返回 `Unsupported`，文件不存在返回 `FileNotFound`。
- 高级能力继续使用明确入口：`importGltfScene` / `importGltfSceneGraph` / `importSkinnedGLTF`。规范化别名 `importGltf` / `importSkinnedGltf` 与原名并存。

------

## 2. 数据契约：材质

### 2.1 `MaterialDesc` [ADR-001, ADR-003]


```
namespace loom {

enum class BlendMode : uint8_t {
    Opaque,        // 无混合
    AlphaBlend,    // 源 alpha 混合
    Additive,      // 加法混合
};

enum class CullMode : uint8_t {
    None,
    Back,
    Front,
};

struct UniformBufferDesc {
    uint32_t binding;
    uint32_t size;
};

struct StorageBufferDesc {
    uint32_t binding;
};

struct ImageViewDesc {
    uint32_t    binding;
    uint32_t    descriptor_count = 1;
    SamplerDesc sampler{};
    // 可选：数组元素独立 sampler；缺失时回退 sampler
    std::vector<SamplerDesc> element_samplers;
    // descriptor indexing 可用时声明 runtime array
    bool        runtime_array = false;
    uint32_t    max_descriptors = 256;
};

struct StorageImageDesc {
    uint32_t      binding = 0;
    TextureFormat format = TextureFormat::RGBA8_UNORM;
    bool          runtime_array = false;
    uint32_t      max_descriptors = 256;
};

struct PushConstantRangeDesc {
    uint32_t offset;
    uint32_t size;
};

enum class CompareOp : uint8_t {
    Never, Less, Equal, LessOrEqual, Greater, NotEqual, GreaterOrEqual, Always,
};

enum class StencilOp : uint8_t {
    Keep, Zero, Replace, IncrementClamp, DecrementClamp, Invert,
    IncrementWrap, DecrementWrap,
};

struct StencilState {
    bool      enable = true;
    CompareOp compare = CompareOp::Always;
    StencilOp fail = StencilOp::Keep;
    StencilOp pass = StencilOp::Keep;
    StencilOp depth_fail = StencilOp::Keep;
    uint8_t   read_mask = 0xFF;
    uint8_t   write_mask = 0xFF;
};

struct MaterialDesc {
    // 必填 [ADR-001]
    std::string vertex_shader;
    std::string fragment_shader;

    // 可选：额外图形阶段；TCS / TES 必须成对提供
    std::string geometry_shader;
    std::string tessellation_control_shader;
    std::string tessellation_evaluation_shader;

    // 可选：设置后为 compute 材质，不能声明任何图形阶段
    std::string compute_shader;

    // 可选：非空时激活 descriptor 系统
    std::vector<UniformBufferDesc>     uniform_buffers;
    std::vector<StorageBufferDesc>     storage_buffers;
    std::vector<ImageViewDesc>         image_views;
    // storage image binding；纹理需 TextureDesc::storage_image=true
    std::vector<StorageImageDesc>      storage_images;
    std::vector<PushConstantRangeDesc> push_constants;

    // 可选：接收逐 item world transform 的 storage binding；-1 关闭
    int32_t item_transform_buffer_binding = -1;

    // 管线状态（全部有默认值，覆盖常见场景）
    bool      requires_depth = false;      // 仅提示 Simple / Compatible / LargeScene 的默认 forward pass；自定义图以 createDepth 为准
    bool      depth_test     = true;       // 仅 requires_depth=true 时生效
    bool      depth_write    = true;       // 仅 requires_depth=true 时生效
    std::optional<StencilState> stencil;    // 需要 pass 的 depth/stencil 附件；reference 由 CommandBuffer 动态设置
    BlendMode blend_mode     = BlendMode::Opaque;
    CullMode  cull_mode      = CullMode::Back;
    uint32_t  patch_control_points = 3;    // 仅细分管线使用
};

} // namespace loom
```



**契约**：

- `vertex_shader` 和 `fragment_shader` 非空，否则 `create_material` 返回 `InvalidMaterialMissingShader`。
- `uniform_buffers` / `storage_buffers` / `image_views` 的 `binding` 跨类别不重复，否则返回 `InvalidMaterialDuplicateBinding`。
- `push_constants` 的每个 range `size` 必须大于 0，否则返回 `InvalidMaterialBinding`。
- `tessellation_control_shader` / `tessellation_evaluation_shader` 必须成对提供，否则返回 `InvalidMaterialMissingShader`；`patch_control_points` 必须非 0，否则返回 `InvalidMaterialBinding`。几何 / 细分阶段不受设备支持时 `create_material` 返回 `VulkanCreationFailed`。
- `compute_shader` 非空时为 compute 材质，此时不得声明 `vertex_shader` / `fragment_shader` / 几何 / 细分阶段，否则返回 `InvalidMaterialBinding`。compute 材质通过 `CommandBuffer::bindComputeMaterial` + `dispatch` 使用。
- **`vertex_shader` / `fragment_shader` 是路径引用，不是 shader 代码本身**。框架按路径去重缓存 `VkShaderModule`；两个 `MaterialDesc` 引用同一路径时，共享同一个模块。`Material` 不拥有 shader 模块的所有权。
- **框架不解析 SPIR-V reflection** [ADR-003]：descriptor 绑定完全依赖 `MaterialDesc` 的显式声明。shader 里用了某个 binding 但 `MaterialDesc` 未声明，运行时验证层会报错，**框架不做补全**。
- `uniform_buffers` / `storage_buffers` / `image_views` / `storage_images` 声明的是"**需要的 binding**"，具体数据通过 `Material::setUniform` / `Material::setStorage` / `Material::setTexture` / `Material::setStorageImage` 提供（见 §3.3，ADR-005）。
- `ImageViewDesc::runtime_array` 与 `StorageImageDesc::runtime_array` 需要 `DeviceCapabilities::runtime_descriptor_array`；不支持时按单 descriptor 回退。`element_samplers` 按元素选择 sampler，超出长度回退到 `sampler`。支持时 runtime array 使用 UPDATE_AFTER_BIND；`Renderer::updateMaterialSamplers` 可在帧外替换逐元素 sampler。
- `TextureDesc::storage_image=true` 为纹理添加 `VK_IMAGE_USAGE_STORAGE_BIT`；storage image 在 graph 中应通过 `PassBuilder::writeStorage()` 声明写访问。
- **depth 归属 [ADR-006]**：深度附件由 `RenderGraph` 的 pass 通过 `PassBuilder::createDepth` 拥有。`MaterialDesc::requires_depth` **只影响** `Simple` / `Compatible` / `LargeScene` 注入的默认 forward pass；一旦使用者 `graph().clear()` 并自定义 pass，该字段被忽略，不得据此隐式创建附件。`Expert` 不注入默认 pass，必须显式 `addPass`。
- **字段变更纪律**：后续新增管线状态字段（如 stencil、多边形模式）时，必须带默认值，且走 ADR。**不允许删除已有字段**。

**为什么用 `std::string` 而非 `std::string_view`**：`MaterialDesc` 可能被拷贝、被存储，`string_view` 的生命周期无法保证。

------
- `CullMode` 使用逆时针（CCW）为正面，与 OBJ / glTF 的三角形绕序一致；`CullMode::Front` 用于描边等需要渲染反面的场景。

## 3. 数据契约：渲染项与句柄

### 3.1 `RenderItem`


```
namespace loom {

struct RenderItem {
    MeshHandle      mesh;                 // ResourceView<Mesh>，可拷贝
    MaterialHandle  material;             // ResourceView<Material>，可拷贝
    glm::mat4       world_transform = glm::mat4(1.0f);
    BoundingBox     bounds;               // 世界空间包围盒；空盒时由框架自动补全
    uint32_t        layer_mask = 0;
    uint64_t        sort_key = 0;         // 框架不解释，供 SubmitPolicy 排序
    uint32_t        custom_data = 0;      // 框架不解释
};

} // namespace loom
```



**契约**：

- `RenderItem` 是 POD-like：**可拷贝、可移动**。持有的是 `ResourceView<T>`（轻量引用），不是 `OwnedResource<T>`（所有者）。
- **生命周期契约**：`RenderItem` 中的 `mesh` / `material` 引用的资源，必须比 `RenderItem` 活得更长。使用者保证（通常是 `OwnedResource` 在 `RenderItem` 提交完成前不销毁）。
- `bounds` 是**世界空间**包围盒。`Renderer::draw` 的便捷 API 会自动计算；`Renderer::submit` 若 `bounds.isValid() == false`，框架用 `transformBounds(mesh->localBounds(), world_transform)` 自动补全。
- **`world_transform` 的 GPU 传递** [ADR-016]：由 `SubmitPolicy` 负责。策略在绘制前把 `world_transform` 写入 `MaterialDesc::uniform_buffers` 中声明的逐 item binding（默认 binding **1**，大小 `sizeof(glm::mat4)`）；材质未声明时策略跳过并记录警告。使用者不得对该 binding 调用 `Material::setUniform`。
- `sort_key` 和 `custom_data` 框架不解释，但 `SubmitPolicy` 可以读取。

### 3.2 句柄与引用类型 [ADR-004]


```
namespace loom {

// 前置声明见 include/loom/Predef.h（Mesh / Material / Pipeline / Texture / Buffer）

// 所有者：不可拷贝、可移动，持有资源所有权
using MeshOwner     = OwnedResource<Mesh>;
using MaterialOwner = OwnedResource<Material>;
using PipelineOwner = OwnedResource<Pipeline>;

// 引用：可拷贝、可移动，不持有资源所有权
using MeshHandle     = ResourceView<Mesh>;
using MaterialHandle = ResourceView<Material>;
using PipelineHandle = ResourceView<Pipeline>;
using TextureHandle  = ResourceView<Texture>;
using BufferHandle   = ResourceView<Buffer>;

// 图内部资源的弱引用
using ResourceHandle = std::variant<TextureHandle, BufferHandle>;

} // namespace loom
```



**契约**：

- `OwnedResource<T>`（§5.2）不可拷贝、可移动、持有所有权。
- `ResourceView<T>`（§5.3）可拷贝、可移动、不持有所有权。
- `ResourceView<T>` 从 `OwnedResource<T>` 构造：`MeshHandle h = meshOwner;`（隐式转换）。
- `ResourceView<T>` 在所有者销毁后**失效**。框架不检测失效，使用失效的 `ResourceView` 是未定义行为（debug 模式可能有断言）。
- 强类型：`MeshHandle` 不能隐式转换为 `MaterialHandle`。
- 这些句柄 / 所有者别名定义在 `include/loom/ResourceHandle.h`，底层类型在前置声明 `include/loom/Predef.h` 中声明。

### 3.3 `Mesh` / `Material` 的最小接口

定义在 `include/loom/Mesh.h` / `include/loom/Material.h`；句柄别名定义在 `include/loom/ResourceHandle.h`。


```
namespace loom {

class Mesh {
public:
    const BoundingBox& localBounds() const noexcept;
    size_t vertexCount() const noexcept;
    size_t indexCount() const noexcept;

    // GPU 资源视图（ADR-021）；不暴露 VkBuffer / VkDeviceMemory
    const VertexLayout& vertexLayout() const noexcept;
    BufferHandle vertexBuffer() const noexcept;
    BufferHandle indexBuffer() const noexcept;
};

class Material {
public:
    // 运行时绑定（ADR-005 / ADR-010）
    Expected<void, Error> setTexture(uint32_t binding, TextureHandle);
    Expected<void, Error> setUniform(uint32_t binding, std::span<const std::byte>);
    Expected<void, Error> setStorage(uint32_t binding, BufferHandle);
    Expected<void, Error> setPushConstants(std::span<const std::byte>);

    // 属性查询
    PipelineHandle pipeline() const noexcept;
    std::span<const std::byte> pushConstantData() const noexcept;
    bool declaresUniform(uint32_t binding) const noexcept;
    int32_t itemTransformBinding() const noexcept;

    // 当前已解析的绑定快照，供 SubmitPolicy 生成实际的 VkWriteDescriptorSet
    struct Binding {
        uint32_t                   binding;
        ResourceHandle             resource;      // texture / storage 绑定；uniform 绑定时为空
        std::span<const std::byte> uniform_data;  // 仅 uniform 绑定有效
    };
    std::span<const Binding> bindings() const noexcept;

    // 明确不暴露：DescriptorSet 实例、VkPipeline
};

} // namespace loom
```



**契约**：

- `Mesh::localBounds()` 返回创建时传入的 `MeshData::local_bounds`。
- `Mesh::vertexLayout()` 返回创建时传入的 `MeshData::layout`；空 Mesh 返回空布局。
- `Mesh::vertexBuffer()` / `indexBuffer()` 返回 GPU buffer 的非拥有视图；对应 buffer 不存在时返回空视图。视图在 `Mesh` 销毁后失效。
- `Material::setTexture` / `setUniform` / `setStorage` 在 `binding` 未在 `MaterialDesc` 中声明时返回 `InvalidMaterialBinding` 错误。
- `Material::setUniform` 的数据长度必须等于 `UniformBufferDesc::size`，否则返回 `InvalidMaterialUniformSize`。
- `Material::setPushConstants` 要求 `MaterialDesc::push_constants` 非空，且数据长度不得超过声明范围的最大 `offset + size`，否则返回 `InvalidMaterialUniformSize`；数据在 `bindMaterial` 时通过 `vkCmdPushConstants` 写入。
- `Material::declaresUniform(binding)` 只反映 `MaterialDesc::uniform_buffers` 的声明，不受 `setUniform` 调用影响；`GpuDrivenSubmitPolicy` 用它判断是否可以安全合并间接绘制。
- `MaterialDesc::item_transform_buffer_binding` 若非负，必须同时出现在 `storage_buffers` 中，否则 `create_material` 返回 `InvalidMaterialBinding`。`Material::itemTransformBinding()` 返回该值（未设置时为 -1）；`SubmitPolicy` 用它选择 per-item transform SSBO 路径。
- 每个 uniform binding 的 GPU buffer 是 `kUniformBufferSlices`（1024）个按 `minUniformBufferOffsetAlignment` 对齐的切片；`bindMaterial` / `bindComputeMaterial` 每次绑定选用新的切片并传 dynamic offset。这样同一材质被多个 item 共享时，每个 draw 持有独立 uniform 值，且不会覆盖仍在执行的上一帧。
- `Material` 是**可变绑定集** [ADR-005]：创建后可以通过 `set_*` 更新 uniform/storage/texture/push constant，不触发管线重建。
- `Material::pipeline()` 返回的句柄由 `CommandBuffer::bindMaterial` 使用；公开 API 不提供单独的 `bindPipeline`（ADR-017）。
- `bindings()` 返回当前值的**只读快照**，有效期到下一次 `set_*` 或 `Material` 销毁；`SubmitPolicy` 不得跨帧持有该 span。
- `MaterialDesc` 是**声明式**的（需要哪些 binding），`Material::bindings()` 是**已解析值**（当前绑了什么）。两者不重复定义同一件事 [ADR-010]。
- `Material` 的 `set_*` 是线程安全的（使用者可以在更新线程和渲染线程同时访问），内部加锁。该条为**实现保证**，契约测试不覆盖（§0.1 的例外）。
- `bindings()` 的快照不提供并发保护：读取快照期间若有其他线程调用 `set_*`，快照会失效；调用方必须自行串行化读取与写入。

------

## 4. 数据契约：窗口、相机与帧

### 4.1 `WindowDesc` / `Window`


```
namespace loom {

// opaque 平台句柄；具体类型由平台适配层定义，公开头文件只用 void*
using NativeWindowHandle = void*;

struct WindowDesc {
    std::string title = "Loom";
    uint32_t    width = 1280;
    uint32_t    height = 720;
    bool        resizable = true;
    bool        fullscreen = false;
    // 默认隐藏；Renderer 在首帧录制完成后自动 show()，避免首帧白屏。
    bool        visible = false;
};

struct MouseButtonState {
    bool down = false;
    bool pressed = false;
    bool released = false;
};

struct MouseState {
    double x = 0.0;
    double y = 0.0;
    double delta_x = 0.0;
    double delta_y = 0.0;
    double scroll_x = 0.0;
    double scroll_y = 0.0;
    MouseButtonState left;
    MouseButtonState right;
    MouseButtonState middle;
};

class Window {
public:
    static Expected<Window, Error> create(WindowDesc);

    bool isOpen() const noexcept;
    void pollEvents();
    void show();
    void hide();
    bool visible() const noexcept;

    uint32_t width() const noexcept;
    uint32_t height() const noexcept;
    const MouseState& mouseState() const noexcept;
    KeyState keyState(Key key) const noexcept;
    std::span<const char32_t> textInput() const noexcept;

    NativeWindowHandle nativeHandle() const noexcept;   // opaque
};

} // namespace loom
```



**契约**：

- `Window` 不碰 Vulkan。职责止于"创建窗口 + 报告尺寸 + 轮询事件"。
- `NativeWindowHandle` 是平台层的 opaque 句柄（通常包装 `GLFWwindow*`），定义在 `include/loom/Window.h`，不引入 GLFW 或 Vulkan 头文件。
- `NativeWindowHandle` 由 `Window` 拥有，`Renderer::create` 使用它创建 surface；使用者不得自行销毁或转移。
- `Window` 可移动、不可拷贝；移动后源对象的 `nativeHandle()` 返回 `nullptr`，`isOpen()` 返回 `false`。
- `isOpen()` 返回 `false` 后，不得再调用 `pollEvents()`。
- `pollEvents()` 触发的 resize 回调会更新 `width()` / `height()`，**不直接通知 `Renderer`**。`Renderer` 在 `begin_frame` 中主动检查尺寸变化。
- `width()` / `height()` 返回 **framebuffer 像素尺寸**，供 swapchain 使用；`WindowDesc::width` / `height` 是窗口逻辑尺寸。
- `pollEvents()` 在调用平台事件循环前清零 `delta_x` / `delta_y` / `scroll_*` 与 `pressed` / `released`；`down` 与光标位置持续保留。
- `MouseState` 的坐标使用窗口逻辑坐标；鼠标按钮只暴露左 / 右 / 中键。
- `WindowDesc::visible` 默认 `false`：窗口创建后保持隐藏，`Renderer` 在首帧录制完成且未失败时自动调用 `show()`，避免设备/资产/管线初始化期间出现白屏。只使用 `Window` 而不创建 `Renderer` 的调用方需要自行 `show()`。
- `show()` / `hide()` 幂等；`visible()` 返回当前平台可见状态。`setFullscreen()` 保持调用前的可见性。

### 4.2 `Camera`


```
namespace loom {

class Camera {
public:
    void setPerspective(float fov_deg, float aspect, float near_plane, float far_plane);
    void lookAt(const glm::vec3& eye, const glm::vec3& target, const glm::vec3& up);

    const glm::mat4& view() const noexcept;
    const glm::mat4& projection() const noexcept;
    glm::mat4 viewProjection() const noexcept;  // projection * view
    glm::vec3 position() const noexcept;

    // 不是资源：使用者持有，不走 LifetimePolicy
};

} // namespace loom
```



**契约**：

- `Camera` 是**使用者状态**，不是框架资源。它不参与 `DeletionQueue`，`Renderer` 不拥有它。
- `PassBuilder::set_camera(const Camera&)` 只是引用它，每帧读取当前矩阵。
- `Camera` 的生命周期由使用者保证"在 `Renderer` 使用它的期间有效"。
- **`Camera` 一旦被 `Renderer::set_camera` 注册，使用者修改它（`lookAt` / `setPerspective`）在下一次 `begin_frame` 时生效。**
- `viewProjection()` 返回 `projection() * view()` 的组合矩阵，用于把世界空间位置直接变换到 clip space；返回值是快照，不随后续相机修改自动更新。
- `setPerspective` 直接生成 **Vulkan NDC** 投影：Y 轴向下、深度范围 `[0, 1]`。世界空间 `+Y` 会渲染到画面顶部，不随 GL/Vulkan 差异上下颠倒。

### 4.3 `FrameParams`


```
namespace loom {

struct FrameParams {
    glm::mat4 view_matrix{1.0f};
    glm::mat4 projection_matrix{1.0f};
    glm::vec3 camera_position{0.0f};
    float     time_seconds = 0.0f;
};

} // namespace loom
```



**契约**：

- `FrameParams` 每帧由 `Renderer` 构造，传入 `RenderGraph::execute`。
- **数据来源**：`Renderer` 内部持有可选的 `Camera*`（通过 `Renderer::set_camera` 注册）。`begin_frame` 时从注册的相机读取矩阵填充 `FrameParams`；未注册时使用默认透视相机（45°、eye `(0, 0, 3)`、看向原点，aspect 随 swapchain 更新）。
- pass 的回调通过 `FrameParams` 访问每帧参数，**禁止**通过闭包捕获每帧变化的参数。
- pass 若通过 `PassBuilder::set_camera` 覆盖相机，`RenderGraph` 在执行该 pass 时用该相机重新构造一份 pass 级 `FrameParams`；回调收到的**始终是该 pass 的生效版本**。

### 4.4 `FrameContext`


```
namespace loom {

class FrameContext {
public:
    // 只读视图
    uint64_t timelineValue() const noexcept;
    uint32_t swapchainImageIndex() const noexcept;
    uint32_t frameIndex() const noexcept;
    float    elapsedTime() const noexcept;
    const FrameParams& frameParams() const noexcept;

    // 有限写接口
    CommandBuffer& commandBuffer() const noexcept;
    DeletionQueue& deletionQueue() const noexcept;

    // 禁止：暴露 Device / SwapChain / Renderer
};

} // namespace loom
```



**契约**：

- `FrameContext` 由 `Renderer::begin_frame()` 返回，生命周期止于 `end_frame()`。
- 构造由 `Renderer` / 内部工厂完成（状态定义在 `src/private/loom/internal/FrameContextState.h`），使用者不能自行创建。
- **不得跨帧持有** `FrameContext` 的引用、指针或拷贝。
- `elapsedTime()` 返回从 `Renderer` 创建到当前帧的秒数（单调递增）。
- `frameParams()` 返回该帧生效的 `FrameParams`（view / projection / camera / time）；pass 内使用 `PassBuilder::set_camera` 时，`RenderGraph` 会为 pass 构造单独的 `FrameParams`，但 `FrameContext::frameParams()` 始终是该帧的默认相机版本。无可用参数时返回单位矩阵与 0 秒的默认值。

### 4.5 `CommandBuffer`（最小接口）


```
namespace loom {

struct Viewport {
    float x = 0.0f, y = 0.0f, width = 0.0f, height = 0.0f;
    float min_depth = 0.0f, max_depth = 1.0f;
};

struct Rect2D {
    int32_t  x = 0, y = 0;
    uint32_t width = 0, height = 0;
};

// 抽象接口：后端实现定义在 src/，契约测试使用 recording fake。
inline constexpr uint32_t kInstanceVertexBinding = 1;

class ComputeCommands {
public:
    virtual ~ComputeCommands() = default;
    virtual void bindComputeMaterial(MaterialHandle) = 0;
    virtual void dispatch(uint32_t group_count_x, uint32_t group_count_y = 1,
                          uint32_t group_count_z = 1) = 0;
};

class IndirectDrawCommands {
public:
    virtual ~IndirectDrawCommands() = default;
    virtual void drawIndexedIndirect(BufferHandle, uint64_t offset,
                                     uint32_t draw_count,
                                     uint32_t stride) = 0;
    virtual void drawIndirect(BufferHandle, uint64_t offset,
                              uint32_t draw_count, uint32_t stride) = 0;
};

class QueryCommands {
public:
    virtual ~QueryCommands() = default;
    virtual void resetQueryPool(QueryPoolHandle, uint32_t first = 0,
                                uint32_t count = 0) = 0;
    virtual void beginQuery(QueryPoolHandle, uint32_t index) = 0;
    virtual void endQuery(QueryPoolHandle) = 0;
};

class SecondaryCommands {
public:
    virtual ~SecondaryCommands() = default;
    virtual void executeCommands(RecordedCommandsHandle) = 0;
};

class CommandBuffer {
public:
    virtual ~CommandBuffer() = default;

    virtual void bindVertexBuffer(uint32_t binding, BufferHandle,
                                  uint64_t offset = 0) = 0;
    virtual void bindIndexBuffer(BufferHandle, uint64_t offset = 0) = 0;
    virtual void bindInstanceBuffer(uint32_t binding, BufferHandle,
                                    uint64_t offset = 0) = 0;
    virtual void bindMaterial(MaterialHandle) = 0;
    virtual void bindMaterial(MaterialHandle, const VertexLayout& layout);

    virtual void draw(uint32_t vertex_count, uint32_t instance_count = 1,
                      uint32_t first_vertex = 0,
                      uint32_t first_instance = 0) = 0;
    virtual void drawIndexed(uint32_t index_count, uint32_t instance_count = 1,
                             uint32_t first_index = 0,
                             int32_t vertex_offset = 0,
                             uint32_t first_instance = 0) = 0;

    virtual void setViewport(const Viewport&) = 0;
    virtual void setViewports(std::span<const Viewport>) = 0;
    virtual void setScissor(const Rect2D&) = 0;
    virtual void setScissors(std::span<const Rect2D>) = 0;
    virtual void setStencilReference(uint32_t reference) = 0;

    virtual void debugMarkerBegin(const char* name, glm::vec4 color) = 0;
    virtual void debugMarkerEnd() = 0;
    virtual EscapeHatch escapeHatch() noexcept = 0;

    // Optional capabilities; nullptr means unsupported (ADR-025).
    virtual ComputeCommands* computeCommands() noexcept { return nullptr; }
    virtual IndirectDrawCommands* indirectDrawCommands() noexcept {
        return nullptr;
    }
    virtual QueryCommands* queryCommands() noexcept { return nullptr; }
    virtual SecondaryCommands* secondaryCommands() noexcept { return nullptr; }
};

// 定义在 include/loom/EscapeHatch.h；Native* 均为 opaque 句柄，不引入 vulkan.h
using NativeCommandBuffer = void*;
using NativeDevice        = void*;
using NativeSemaphoreHandle = void*;

class EscapeHatch {
public:
    NativeCommandBuffer command_buffer() const noexcept;
    NativeDevice        device() const noexcept;
};

} // namespace loom
```



**契约**：

- `CommandBuffer` 只在 `FrameContext` 或 `PassBuilder::setCallback` 的有效期内可用。
- `CommandBuffer` 是抽象接口；所有 `bind*` / `draw*` / `set*` 方法只是转发到后端的 `VkCommandBuffer`，**不做状态追踪**（状态追踪由 `RenderGraph` 负责）。契约测试用 recording fake 实现该接口。
- `bindMaterial(MaterialHandle)` 的兼容重载无法在未知 mesh 布局下选择 pipeline；Vulkan 后端会打印一次警告并丢弃后续 draw。正常路径必须使用 `bindMaterial(MaterialHandle, const VertexLayout&)`。后者原子地绑定 pipeline 与 descriptor set [ADR-017]。
- `bindMaterial(MaterialHandle, const VertexLayout&)` [ADR-021] 允许后端按 mesh 布局选择或校验 pipeline；默认实现必须等价于 `bindMaterial(MaterialHandle)`。layout 只在本次绑定内有效，后端不得跨帧保存引用。
- `debugMarkerBegin` / `debugMarkerEnd` 自动打 `VkDebugUtilsLabel`，必须在同一次 `execute` 内成对调用。
- `escapeHatch()` 是 R5 指定的唯一原生 Vulkan 入口。通过它录制的屏障、绑定、提交，**同步责任由使用者承担**，框架不为其补屏障。

------

## 5. 资源与所有权契约

### 5.1 `Error` / `Expected<T, Error>`


```
namespace loom {

struct Error {
    enum class Code : uint8_t {
        // 资源创建
        ShaderFileNotFound,
        ShaderCompileFailed,
        VulkanCreationFailed,
        PlatformInitFailed,
        // Mesh
        InvalidMeshLayout,
        InvalidMeshStride,
        InvalidMeshIndexRange,
        InvalidMeshEmptyAttributes,
        InvalidMeshBoundsMismatch,
        // Material
        InvalidMaterialMissingShader,
        InvalidMaterialDuplicateBinding,
        InvalidMaterialBinding,           // setTexture/setUniform 的 binding 未声明
        InvalidMaterialUniformSize,       // setUniform 的数据长度与声明不符
        // 策略
        InvalidPolicyCombination,
        PolicyChangeMidFrame,
        InvalidLifetimeToken,
        CommandPoolInUse,
        InvalidAllocationRequest,
        // 通用
        OutOfMemory,
        NotImplemented,
    };

    Code        code;
    std::string message;
};

template<typename T>
class Expected {
public:
    explicit operator bool() const noexcept;    // true 表示有值
    T&       operator*();                        // 前提：bool(*this)
    const T& operator*() const;
    T*       operator->();
    const T* operator->() const;
    Error&       error();                        // 前提：!bool(*this)
    const Error& error() const;

    // 构造：从值或错误构造
    Expected(T value);
    Expected(Error error);
};

} // namespace loom
```



**契约**：

- `Expected<T, Error>` 的 API 与 `std::expected<T, Error>` 语义一致。若编译器支持 C++23，用 `std::expected`；否则用上面的简化实现。
- `operator*` / `operator->` / `error()` 在前提不满足时是未定义行为（debug 模式断言）。
- **所有可能失败的公开 API 返回 `Expected<T, Error>`**，创建失败不崩溃。
- **四个经过论证的例外**：① `mesh_data::from_*` / `geometry` 失败返回空 `MeshData`（§1.5）；② `RenderGraph::compile()` 返回 `bool`，定义期错误通过日志输出（§7.2）；③ `App` 的 `create*` 是原型入口，失败时打印并退出（§6.2）；④ `Material::set_*` 的线程安全是运行时保证，不是可测契约（§3.3）。其余失败路径一律返回 `Expected`。
- `Error::message` 必须包含足够定位问题的信息（文件路径、Vulkan 错误码、binding 编号等）。

### 5.2 `OwnedResource<T>`


```
namespace loom {

template<typename T>
class OwnedResource {
public:
    OwnedResource() noexcept = default;
    ~OwnedResource();                          // 推入 DeletionQueue

    OwnedResource(OwnedResource&&) noexcept;
    OwnedResource& operator=(OwnedResource&&) noexcept;
    OwnedResource(const OwnedResource&) = delete;
    OwnedResource& operator=(const OwnedResource&) = delete;

    T* get() const noexcept;
    T* operator->() const noexcept;            // 等价于 get()
    ResourceView<T> view() const noexcept;     // 派生视图
    explicit operator bool() const noexcept;

private:
    std::weak_ptr<ResourceManager> manager_;
    T* handle_ = nullptr;
};

} // namespace loom
```



**契约**：

- 析构**只做一件事**：把 `handle_` 推入 `ResourceManager` 的 `DeletionQueue`（`ManualLifetimePolicy` 见下条）。**不查询任何同步状态**（见 `05-LOOM-ARCHITECTURE.md` R6）。推入时使用 `ResourceManager::currentRetireValue()`（由胶水层每帧设置），因此仍不需要访问 `SyncPolicy`。
- **`ManualLifetimePolicy`**：析构不立即 retire，而是把 token 与删除器留给 `ResourceManager`；资源在显式 retire 或 `Renderer` 销毁时释放。把 owner 移动赋值为空 owner（`owned = MeshOwner{}`）即显式 retire。`AutoLifetimePolicy` / `RefCountLifetimePolicy` 仍在 owner 析构时立即走 `retire` / `release`。
- 移动后，源对象的 `handle_` 为 `nullptr`，`operator bool()` 返回 `false`。
- `get()` / `operator->` 返回的指针在所有者析构前有效；不要保存它超过所有者的生命周期。
- `view()` 返回 `ResourceView<T>`，可安全地交给 `RenderItem` 或 `Material::set_*`。
- **`manager_` 已过期时**（`Renderer` 已销毁）：析构不推入队列，资源随 `VkDevice` 一起销毁。这是预期行为，不是泄漏。

### 5.3 `ResourceView<T>` [ADR-004]


```
namespace loom {

template<typename T> class BorrowedResource;  // §5.4
template<typename T> class SharedResource;    // §5.4

template<typename T>
class ResourceView {
public:
    ResourceView() noexcept = default;                        // 空视图
    ResourceView(const OwnedResource<T>& owner) noexcept;      // 从所有者构造
    ResourceView(const BorrowedResource<T>& borrowed) noexcept; // §5.4，不拥有
    ResourceView(const SharedResource<T>& shared) noexcept;     // §5.4，不拥有
    // 可拷贝、可移动、析构不销毁任何东西

    T* get() const noexcept;
    explicit operator bool() const noexcept;
};

} // namespace loom
```



**契约**：

- `ResourceView<T>` 是**轻量引用**：内部只持有一个 `T*`，没有 `weak_ptr`、没有引用计数。
- 从 `OwnedResource<T>` 构造时，取 `owner.get()`。
- 从 `BorrowedResource<T>` / `SharedResource<T>` 构造时，只取底层 `T*`；视图**不延长**底层对象的生命周期，包装必须比视图活得长。
- **不得从临时** `BorrowedResource` / `SharedResource` 构造视图；`SharedResource` 的 `shared_ptr` 至少有一个持有者（通常是包装本身）。
- **生命周期契约**：`ResourceView<T>` 引用的资源必须比视图本身活得长。使用者保证（通常通过持有 `OwnedResource<T>` 到视图不再使用）。
- `ResourceView<T>` 在所有者销毁后失效，使用失效视图是未定义行为。
- `ResourceView<T>` 可拷贝、可移动，没有额外的运行时开销。

### 5.4 `BorrowedResource<T>` / `SharedResource<T>`


```
namespace loom {

template<typename T>
class BorrowedResource {
public:
    // on_release 是"引用归零通知"，不是"释放"
    // 框架不销毁 T，只通知外部"框架不再使用它"
    BorrowedResource(T* external, std::function<void()> on_release = {});
    ~BorrowedResource();   // 调用 on_release（若有），不销毁 T

    BorrowedResource(const BorrowedResource&) = delete;
    BorrowedResource& operator=(const BorrowedResource&) = delete;
    BorrowedResource(BorrowedResource&&) noexcept;
    BorrowedResource& operator=(BorrowedResource&&) noexcept;

    T* get() const noexcept;   // 不转移所有权
};

template<typename T>
class SharedResource {
public:
    explicit SharedResource(std::shared_ptr<T>);
    std::shared_ptr<T> get() const noexcept;
};

} // namespace loom
```



**契约**：

- `BorrowedResource` 的析构**绝不调用任何 Vulkan 销毁函数**。
- `BorrowedResource::get()` 返回外部指针，**不转移所有权**；`BorrowedResource` 不可拷贝、可移动，移动后源对象 `get()` 返回 `nullptr`，且不得再调用 `on_release`。
- `SharedResource(std::shared_ptr<T>)` 保存一份 `shared_ptr`；`get()` 返回其拷贝；引用计数线程安全。
- `ResourceView<T>` 可从这两种包装构造（§5.3），但视图不持有包装；包装必须比视图活得长。
- 四种资源角色在类型上可见：`OwnedResource` / `ResourceView` / `BorrowedResource` / `SharedResource`；`ExternalSemaphore` 是额外的一种外部同步所有权语义（§5.6）。

### 5.5 `DeletionQueue`


```
namespace loom {

class DeletionQueue {
public:
    // 泛型接口：不暴露 Vulkan 类型
    // 使用 ResourceManager::currentRetireValue() 作为 retire_value
    void push(std::function<void()> deleter);

    // 显式指定 retire_value：仅当 timeline >= retire_value 时才销毁
    void push(uint64_t retire_value, std::function<void()> deleter);

    // 参数化时间线值：处理所有 retire_value <= gpu_timeline_value 的条目
    void process(uint64_t gpu_timeline_value);

    size_t size() const noexcept;
};

// 内部接口（不进入 Loom.h）：胶水层每帧设置 currentRetireValue
class ResourceManager {
public:
    DeletionQueue& deletionQueue() noexcept;
    uint64_t       currentRetireValue() const noexcept;
    void           setCurrentRetireValue(uint64_t) noexcept;
};

} // namespace loom
```

`ResourceManager::adopt<T>(T*)` 定义在 `src/private/loom/internal/ResourceManager.h`，由框架内部使用；它把 `T*` 的所有权转成 `OwnedResource<T>`，使用者不直接调用。

**契约**：

- `DeletionQueue` 按 **push 顺序扫描**；相同 `retire_value` 的条目保持 FIFO。未到期的条目保留到后续 `process`。
- `process(timeline_value)` 处理所有 `retire_value <= timeline_value` 的条目，调用对应的 `std::function<void()>`。
- `push(deleter)` 的 `retire_value` 取 `ResourceManager::currentRetireValue()`；该值由胶水层每帧从 `SyncPolicy` 取出后注入，且胶水层必须保证它代表**销毁安全点**（不早于资源最后一次被 GPU 使用的那一帧），`DeletionQueue` 自身仍不查询同步状态（R6）。
- **不得查询 `SyncPolicy` 的状态**（R6）。`timeline_value` 由 `LifetimePolicy` 或胶水层注入。
- **线程安全**：`push` 可以在任意线程调用，内部加锁。`process` 在同一时刻只能被一个线程调用。`process` 运行期间 `push` 的新条目**不**保证被本次处理，留到下次 `process`。
- **不暴露 Vulkan 类型**：Vulkan 资源的具体销毁逻辑由 `ResourceManager` 内部封装，`DeletionQueue` 只接受泛型 `std::function<void()>`。

### 5.6 `ExternalSemaphore`


```
namespace loom {

// 定义在 include/loom/ExternalSemaphore.h，不进入 Loom.h 聚合头
class ExternalSemaphore {
public:
    // 包装外部拥有的原生信号量；框架不销毁它
    static Expected<ExternalSemaphore, Error> create(NativeSemaphoreHandle);

    ExternalSemaphore(const ExternalSemaphore&) = delete;
    ExternalSemaphore& operator=(const ExternalSemaphore&) = delete;
    ExternalSemaphore(ExternalSemaphore&&) noexcept;
    ExternalSemaphore& operator=(ExternalSemaphore&&) noexcept;

    // opaque 句柄，通过 escapeHatch() 转为原生类型
    NativeSemaphoreHandle handle() const noexcept;

    // 框架提交后调用，通知外部；再次设置会替换上一个回调
    void onFrameSubmitted(std::function<void(uint64_t)>);

    // 框架内部钩子：提交后以本帧时间线值调用已注册回调
    void notifyFrameSubmitted(uint64_t timeline_value);

    // 外部销毁时调用，通知框架不再使用
    void notifyDestroyed();
};

} // namespace loom
```



**契约**：

- `ExternalSemaphore` 是**第五种所有权语义**（四种资源角色之外的外部同步对象）：外部拥有，框架协作。
- **定义在 `internal/` 目录下**，不进入公开聚合头 `Loom.h`。只有需要外部同步的高级使用者才 include 它。
- `create(handle)` 只包装原生句柄，不取得所有权；无效句柄返回 `VulkanCreationFailed`，`message` 包含句柄信息。
- `NativeSemaphoreHandle` 是 `EscapeHatch.h` 中的 opaque 句柄；其构造/解释由外部适配层负责，框架只透传；`ExternalSemaphore` 不引入 `<vulkan/vulkan.h>`。
- 不可拷贝、可移动；移动后源对象失效，`handle()` 返回空句柄。
- 框架**不销毁** `ExternalSemaphore` 的原生句柄。
- `onFrameSubmitted` 只保存一个回调，再次调用替换；框架在提交后经 `notifyFrameSubmitted(timeline_value)` 以本帧时间线值调用它。
- `notifyDestroyed()` 之后，框架不得再访问该信号量；`handle()` 返回空句柄。
- 注入方式：`createExternalSyncPolicy(ExternalSemaphore&)`（06 §2.1）。策略只持有引用，不拥有；包装必须比策略活得长。外部同步策略必须与 `ManualLifetimePolicy` 组合（06 §2.0）。

------

## 6. 门面契约

### 6.1 `Renderer`


```
namespace loom {

class Renderer {
public:
    static Expected<Renderer, Error> create(Window&, Profile);

    // 资源创建
    Expected<MeshOwner, Error>     create_mesh(MeshData);
    Expected<MaterialOwner, Error> create_material(MaterialDesc);
    Expected<TextureOwner, Error>  create_texture(
        const TextureDesc&, std::span<const std::byte> pixels);
    // 首帧前预热：按 default forward pass 的颜色/深度格式预创建材质管线
    void warmupPipeline(MaterialHandle, const VertexLayout&);

    // 异步上传：submit 后返回 token，下一次 graphics 提交等待其 semaphore
    Expected<AsyncBufferUpload, Error> upload_buffer_async(
        const BufferDesc&, std::span<const std::byte>);
    Expected<AsyncTextureUpload, Error> upload_texture_async(
        const TextureDesc&, std::span<const std::byte>);
    Expected<void, Error> wait_async_upload(uint64_t token);
    void poll_async_uploads();

    // 独立 compute queue 提交；compute pass 也可通过 PassBuilder::set_compute_queue
    Expected<uint64_t, Error> enqueue_async_compute(
        const std::function<void(CommandBuffer&)>&);
    Expected<void, Error> wait_async_compute(uint64_t token);

    // 帧外替换 image view 的逐元素 sampler（内部等待设备后销毁旧 sampler）
    Expected<void, Error> update_material_samplers(
        MaterialHandle, uint32_t binding, std::span<const SamplerDesc>);

    // 相机注册
    void set_camera(Camera*);   // nullptr 表示取消注册

    // 便捷 API：自动用 mesh.local_bounds 和 sort_key=0 构造 RenderItem
    void draw(MeshHandle, MaterialHandle);
    void draw(MeshHandle, MaterialHandle, const glm::mat4& world_transform);

    // 全控入口：需要自定义 sort_key / layer_mask / custom_data 时使用
    void submit(std::span<const RenderItem>);

    // 图的访问：返回引用，在 Renderer 生命周期内有效
    RenderGraph& graph() noexcept;

    // 策略替换：必须在帧边界进行，返回错误表示非法组合或帧中间调用
    Expected<void, Error> set_sync_policy(std::unique_ptr<SyncPolicy>);
    Expected<void, Error> set_submit_policy(std::unique_ptr<SubmitPolicy>);
    Expected<void, Error> set_cull_policy(std::unique_ptr<CullPolicy>);
    // ... 其余策略同理

    // 帧驱动
    FrameContext begin_frame();
    void         end_frame();

    // 最近一次完成的 GPU 帧耗时（秒）；不支持 timestamp 时为 0
    float gpu_frame_time_seconds() const noexcept;
};

} // namespace loom
```



**契约**：

- `create(window, profile)` 是**唯一**创建 `Renderer` 的方式。构造 `Renderer` 后，`Window` 的生命周期必须长于 `Renderer`。
- `draw` 是 `submit` 的语法糖：`draw(mesh, material)` 等价于 `submit({RenderItem{mesh, material, identity, transformBounds(mesh->localBounds(), identity), 0, 0, 0}})`。
- `submit` 不立即发 draw，只把 items 推入本帧列表。
- **`submit` 对 `bounds` 的处理**：若 `item.bounds.isValid() == false`，框架用 `transformBounds(item.mesh->localBounds(), item.world_transform)` 自动补全；若 `isValid() == true`，使用使用者提供的值。
- `graph()` 返回的引用在 `Renderer` 生命周期内有效，**不得跨帧持有**。
- `create_texture(desc, pixels)` 上传 CPU 像素并返回 `TextureOwner`，可直接传给 `Material::setTexture`。当前只支持 `mip_levels == 1` 且 `array_layers == 1`（否则返回 `NotImplemented`）；`pixels` 字节数必须等于 `width * height * format 字节数`（否则返回 `InvalidAllocationRequest`）。上传完成后纹理处于 `SHADER_READ_ONLY_OPTIMAL`。
- `warmupPipeline(material, layout)` 在材质与 mesh 就绪后、首帧前调用，按 default forward pass 的渲染目标（swapchain 颜色格式 + D32 深度、1 sample）预创建该材质/布局的图形管线，避免首次绘制时在帧内编译。headless（无 swapchain）、compute 材质或强制 legacy 渲染路径下为 no-op。
- `gpu_frame_time_seconds()` 返回最近一次**已完成**帧的 GPU 时间（基于 timestamp query）；设备不支持 timestamp 或尚无已完成帧时返回 0。该值在帧槽复用时更新，不阻塞当前帧录制。
- `set_*_policy` **返回 `Expected<void, Error>`**，在以下情况返回错误：
  - 帧中间调用（`begin_frame` 之后、`end_frame` 之前）→ `PolicyChangeMidFrame`
  - 非法组合（见 `06-LOOM-CHOICE-POINTS.md` §2.0 兼容性矩阵）→ `InvalidPolicyCombination`
- `begin_frame` / `end_frame` 必须成对调用。`begin_frame` 之前调用 `end_frame`、或 `end_frame` 之前再次 `begin_frame`，是未定义行为（debug 模式下断言）。
- **`set_camera` 注册相机后**，`begin_frame` 从相机读取矩阵填充 `FrameParams`。`set_camera(nullptr)` 取消注册，回退到默认透视相机（45°、eye `(0, 0, 3)`、看向原点）。

### 6.2 `App`


```
namespace loom {

class App {
public:
    // 原型入口：创建失败时打印错误并退出，不返回 Expected
    static App create(std::string title);

    MeshOwner     create_mesh(MeshData);
    MaterialOwner create_material(MaterialDesc);

    void draw(MeshHandle, MaterialHandle);
    void draw(MeshHandle, MaterialHandle, const glm::mat4& world_transform);

    // 阻塞式主循环，内部使用 Profile::Simple
    void run(std::function<void()> frame_callback);
};

} // namespace loom
```



**契约**：

- `App` 是 `Renderer` 的便捷封装，内部使用 `Profile::Simple`。
- **`App::create(title)` 使用默认窗口尺寸**：`WindowDesc{ .title = title, .width = 1280, .height = 720, .resizable = true }`。
- `App::run` 内部循环：`pollEvents` → `begin_frame` → `frame_callback` → `end_frame`。
- `App` 的错误处理策略：`create` / `create_mesh` / `create_material` 失败时**打印错误并退出**（因为 `App` 定位为原型/演示用途），因此这些接口**不返回 `Expected`**，这是 §5.1 的例外之一。
- 需要错误码、恢复或更细粒度控制时，使用者应使用 `Renderer` 而非 `App`。

------

## 7. 渲染图契约

### 7.0 `SubmitContext` [ADR-008]

策略访问帧内数据的唯一通道。**策略不得持有 `Renderer`、`RenderGraph` 或其他策略的指针。**


```
namespace loom {

struct SubmitContext {
    CommandBuffer&             command_buffer;
    const FrameParams&         frame_params;   // pass 级生效版本
    const FrameContext&        frame;
    std::span<const RenderItem> items;          // 本帧 items（已剔除后的可见集）
    MaterialHandle             override_material; // ADR-015；空视图 = 使用 item.material

    BufferHandle indirect_commands;
    uint32_t     indirect_stride;
    bool         gpu_culled;
    BufferHandle item_transforms; // 与 items 同序的 mat4 SSBO

    bool supports_multi_draw_indirect;
    bool supports_draw_indirect_first_instance;
};

class SubmitPolicy {
public:
    virtual ~SubmitPolicy() = default;
    virtual void submit(const SubmitContext&) = 0;
    virtual const char* name() const noexcept = 0;
    virtual bool requiresGpuDriven() const noexcept { return false; }
};

// 具体实现定义在 src/policy/SubmitPolicies.cpp（ADR-020）
std::unique_ptr<SubmitPolicy> createCpuSortedSubmitPolicy(
    uint32_t per_item_transform_binding = 1);
std::unique_ptr<SubmitPolicy> createImmediateSubmitPolicy(
    uint32_t per_item_transform_binding = 1);

} // namespace loom
```

**契约**：

- `SubmitContext` 仅在单次 `submit` 调用内有效，策略不得保存其引用或其中的 span。
- `items` 是 `CullPolicy` 处理后的可见集；若未启用剔除，则是 `Renderer::submit` 推入的原始列表。材质覆盖不改变这个集合。剔除发生在 pass 执行之前，使用 `Renderer::set_camera` 注册的默认相机；pass 级 `PassBuilder::set_camera` 不改变剔除结果（06 §2.6）。
- `command_buffer` 已处于录制状态（`RenderGraph` 负责 begin/end），策略只追加命令。
- `override_material` [ADR-015] 由 `PassBuilder::submitItems()` 的实参填充；空视图表示逐个使用 `item.material`，非空表示本批全部使用它。策略不得改写 `items` 或 `override_material`。
- 当材质声明 `item_transform_buffer_binding >= 0` 时，`SubmitPolicy` 把该 storage binding 指向 `context.item_transforms`，并跳过逐 item uniform 写入（ADR-016 的 binding 1 路径）。CPU 路径使用 `firstInstance = item 在 items 中的下标`；GPU-driven 路径由 indirect 命令的 `firstInstance` 携带同一值，shader 用 `gl_InstanceIndex` 索引变换数组。此模式下允许按 mesh / material 合并 indirect draw。
- `item_transforms` 与 `items` 同序，生命周期只到本次 `execute()`；`Renderer` 负责每帧上传并插入 host-write → vertex-shader-read 屏障。
- `supports_multi_draw_indirect == false` 时 `GpuDrivenSubmitPolicy` 不做合批，每次只发 `draw_count = 1`。`supports_draw_indirect_first_instance == false` 时 compute 把 `firstInstance` 写 0；使用 storage transform 的材质回退 CPU 提交（直接 draw 时 `firstInstance` 仍可用）。

### 7.1 `PassBuilder`


```
namespace loom {

class PassBuilder {
public:
    // 资源声明
    TextureHandle createTexture(std::string_view name, TextureDesc);
    TextureHandle createDepth(std::string_view name, DepthDesc);
    BufferHandle  createBuffer(std::string_view name, BufferDesc);
    // 导入调用方拥有的资源；图不销毁它
    TextureHandle importTexture(std::string_view name, TextureHandle);
    BufferHandle  importBuffer(std::string_view name, BufferHandle);

    // 依赖声明
    void read(ResourceHandle);
    void write(ResourceHandle);
    void readWrite(ResourceHandle);
    // compute 写 storage buffer / storage image；产生 GENERAL + compute 屏障
    void writeStorage(ResourceHandle);

    // 将本 pass 回调录制到 compute queue（异步计算，ADR-026）
    void setComputeQueue();

    // 输出声明：本 pass 写入当前帧 swapchain 图像，并成为图的呈现源（ADR-014）
    void writeSwapchain();

    // MSAA resolve：source 必须是多采样颜色附件，target 必须是同格式单采样纹理
    void resolve(ResourceHandle source, ResourceHandle target);
    // 直接把多采样颜色附件 resolve 到 swapchain；本 pass 成为呈现源
    void resolveSwapchain(ResourceHandle source);

    // 将本帧的 RenderItem 列表喂入图；可选整批材质覆盖（ADR-015）
    void submitItems(MaterialHandle override_material = {});

    // 相机（每 pass 可以指定不同相机）
    void setCamera(const Camera&);

    // 原始命令录制（逃生舱）
    void setCallback(std::function<void(CommandBuffer&, const FrameParams&)>);
};

} // namespace loom
```



**契约**：

- `PassBuilder` 的方法**只在定义期**（`addPass` 的 lambda 内）被调用。
- `createTexture` / `createDepth` / `createBuffer` 返回的句柄**归 `RenderGraph` 所有**。句柄的生命周期从 `create_*` 调用开始，到 `RenderGraph::clear()` 或 `Renderer` 销毁时结束。**`compile()` 不会使句柄失效**；`clear()` 之后所有句柄失效，需重新 `addPass`。
- 跨 pass 引用资源时，在 `addPass` 之前声明句柄变量，由先执行的 `addPass` lambda 赋值、后执行的 lambda 读取（定义期按声明顺序执行，见 §7.2）。
- `writeSwapchain()` [ADR-014]：声明当前帧的 swapchain 图像是本 pass 的颜色附件，且本 pass 是图的呈现源。每个图**恰好一个** pass 调用它；零个或多个 → `compile()` 返回 `false`。不返回句柄，swapchain 图像不可被 `read()` / `write()` / 采样。声明与 swapchain 图像索引无关，resize / 重建后无需重新 `addPass`。
- `resolve(source, target)`：声明 MSAA resolve。`source` 的 `TextureDesc::sample_count` 必须大于 1，`target` 必须为同格式、`sample_count == 1` 的颜色纹理。`source` 会被隐式声明为本 pass 的颜色附件；resolve 目标作为本 pass 的写资源参与屏障规划。每个 pass 最多一个 resolve，且不能与 `setSubpasses()` 组合；多子通道请用 `SubpassDesc::resolve_color` / `resolve_depth`。
- `SubpassDesc::resolve_color` / `resolve_depth` [ADR-029]：为单个 subpass 声明 MSAA color/depth resolve 目标（single-sample）。仅在 `setSubpasses()` 中使用，不能与 pass 级 `resolve()` / `resolveDepth()` 混用。源附件必须多采样；resolve 目标作为写资源参与屏障规划，subpass 间的 resolve→input 过渡由 subpass 依赖负责。
- `resolveSwapchain(source)`：`source` 必须为多采样颜色附件；本 pass 把它 resolve 到当前 swapchain 图像并成为呈现源。与 `writeSwapchain()` 一样，每个图恰好一个呈现源。
- `readCrossFrame(resource)` [ADR-030]：声明跨帧读取（读取上一帧写出的资源，如时间性 history）。参与屏障与布局转换，但不建立本帧内“写该资源的 pass → 读该资源的 pass”依赖，从而允许本帧稍后写回同一资源而不形成环。调用方必须保证该资源每帧都被写回。
- 使用 MSAA 时，同一 subpass 的深度附件必须与颜色附件的 `sample_count` 一致（多子通道中采样数不匹配的 subpass 不引用深度附件）。MSAA color/depth resolve 在动态渲染与 legacy render pass（单子通道与多子通道）下均支持；legacy 深度 resolve 需 `supportedDepthResolveModes` 支持对应模式。多采样深度不能被普通 sampler 采样，需先做 depth resolve。
- 一个普通 pass 可多次调用 `write()` 声明多个颜色附件；执行时按声明顺序作为 MRT 附件。`write(texture)` 与 `writeSwapchain()` 组合时 swapchain 固定为附件 0，其余颜色附件依次跟随，不再丢弃 `write(texture)`。
- `setSubpasses()` 的 pass 级 `setCallback()` / `submitItems()` 在最后一个 subpass 内执行一次；若 pass 级调用了 `writeSwapchain()` 而所有 subpass 都未声明，则第一个 subpass 自动写入 swapchain。
- `importTexture` / `importBuffer` 把调用方拥有的资源登记进图；图只借用原生 image/view/buffer，不销毁它们，资源必须活到 `clear()` 或图销毁。
- `submitItems()` [ADR-015]：消费本帧经 `CullPolicy` 过滤后的 items，用当前 `SubmitPolicy` 提交。items 由 `RenderGraph::execute` 的第三个参数提供，**不通过 `Renderer` 反查**。
- `submitItems(override_material)` [ADR-015]：`override_material` 非空时，本次调用中的所有 item 都以它绘制；空视图时逐个使用 `item.material`。只影响材质绑定，不改变 items 的集合、数量、顺序或内容。同一 pass 可多次调用，每次是独立批次。
- 覆盖材质必须与 mesh 的 `VertexLayout` 兼容；若当前 `SubmitPolicy` 写入逐 item `world_transform`（ADR-016），覆盖材质必须声明同一 binding。
- `set_camera(camera)` 覆盖 `Renderer` 注册的默认相机，仅对本 pass 生效。
- `setCallback` 的回调**每帧执行一次**，签名带 `FrameParams`。**禁止**通过闭包捕获每帧变化的参数。与 `writeSwapchain()` 组合时，框架仍负责附件绑定与布局转换，回调只录制绘制命令。

### 7.2 `RenderGraph`


```
namespace loom {

class RenderGraph {
public:
    // 清除所有已声明的 pass 和资源，回到空图状态
    void clear();

    // 定义期：只描述"要什么"；lambda 在 addPass 时执行一次
    void addPass(std::string_view name,
                 std::function<void(PassBuilder&)> declare);

    // 已声明的 pass 数量；索引与 addPass 顺序一致
    uint32_t passCount() const noexcept;

    // 运行时启用/禁用 pass：保留资源与依赖，但跳过执行和屏障规划
    void setPassEnabled(uint32_t pass_index, bool enabled);

    // 编译期：依赖分析、屏障插入、资源生命周期推断；图被修改后由 beginFrame 自动重编译
    bool compile();

    // 执行期：每帧调用；items 为本帧 Renderer 收集的列表
    void execute(CommandBuffer&, const FrameParams&, std::span<const RenderItem> items,
                 DeletionQueue* deletion_queue = nullptr);

    // 可调试性：compile() 之后、execute() 之前可调用
    std::string exportDot() const;
    std::string exportJson() const;
};

} // namespace loom
```



**契约**：

- `addPass` 的 lambda 只在**定义期**调用一次。
- **修改时机**：`addPass` / `clear` 只能在 `Renderer::begin_frame` 之前调用，或在两帧之间调用。`compile()` 之后、`execute()` 之前调用 `addPass` 是未定义行为（debug 断言）。
- `Renderer::begin_frame` 内部会检测图是否被修改（通过版本号），若被修改则自动重新 `compile()`。
- `execute` 之前必须 `compile()`。`compile` 之前调用 `execute` 是未定义行为（debug 断言）。
- `compile()` 返回 `false` 表示图定义有误（如依赖循环、资源未声明、swapchain 输出数量不是恰好一个），此时 `execute` 不得调用。这是 §5.1 的例外：定义期错误返回 `bool` + 日志，不进入运行时 `Expected` 通道。
- `items` 由 `Renderer::end_frame` 传入，是 `Renderer::submit` / `draw` 收集并经 `CullPolicy` 过滤后的列表；pass 内通过 `submitItems()` 消费。`submitItems(override_material)` 只覆盖材质，不改变该列表。
- **呈现**：`Renderer` 在 `writeSwapchain()` [ADR-014] 声明的 pass 完成后才提交 present。该 pass 之前，框架把 swapchain 图像转为 `COLOR_ATTACHMENT_OPTIMAL`；之后转为 `PRESENT_SRC_KHR`。呈现源 pass 不必是定义顺序中的最后一个。
- `exportDot` / `exportJson` 在 `compile()` 之后、`execute()` 之前可调用，输出包含 pass 依赖边、资源存活区间、插入的屏障，以及 swapchain 汇点与 present 边（ADR-014）。
- `clear()` 之后，所有之前 `addPass` 的声明失效，需要重新 `addPass`。
- `setPassEnabled(index, enabled)` 只改变执行与屏障规划，不改变 pass 的资源、依赖或拓扑顺序；被禁用的 pass 仍保留其图资源。该调用会使图需要重新 `compile()`，越界索引被忽略。
- `passCount()` 返回当前已声明的 pass 数量，索引与 `addPass` 的调用顺序一致。

**当前实现**：`addPass` 在定义期立即执行一次；`compile()` 建立 writer → reader 依赖边，用稳定拓扑排序（声明序号作为同层顺序），检测依赖环、未声明资源与 swapchain 输出数量；同时规划图资源（color / depth / buffer）的屏障与布局，交给 `RenderGraphBackend` 在 `execute()` 的 pass 前注入。`execute()` 按拓扑序执行，应用 pass 级 `Camera`，先调用 callback，再按 `submitItems()` 批次调用注入的 `SubmitPolicy`。`exportDot()` / `exportJson()` 已包含 pass 依赖边、资源存活区间、屏障计划与 swapchain 汇点 / present 边。Vulkan 后端通过 `VulkanGraphBackend` 创建 / 销毁图资源并录制屏障；swapchain 的最终 `PRESENT_SRC_KHR` 转换仍由 `VulkanContext::endFrame` 负责。

### 7.3 资源描述类型


```
namespace loom {

enum class TextureFormat : uint8_t {
    RGBA8_UNORM, RGBA8_SRGB, RGBA16_FLOAT, RGBA32_FLOAT,
};

struct TextureDesc {
    TextureFormat format = TextureFormat::RGBA8_SRGB;
    uint32_t      width  = 0;    // 0 = 跟随 swapchain
    uint32_t      height = 0;
    uint32_t      mip_levels = 1;
    uint32_t      array_layers = 1;
    uint32_t      sample_count = 1;  // >1 时为 MSAA 附件
};

enum class DepthFormat : uint8_t {
    D32, D24S8, D32S8,
};

struct DepthDesc {
    DepthFormat format = DepthFormat::D32;
    uint32_t    width  = 0;
    uint32_t    height = 0;
    uint32_t    sample_count = 1;  // 必须与颜色附件匹配
};

struct BufferDesc {
    size_t   size_bytes;
    // 用途标记（vertex / index / uniform / storage）
    uint32_t usage_flags = 0;
};

} // namespace loom
```



**契约**：

- `width` / `height` 为 0 时，`createTexture` / `createDepth` 自动使用 swapchain 尺寸。
- `BufferDesc::usage_flags` 的具体位定义由实现阶段确定，走 ADR。
- **这些类型的最小定义满足了 `PassBuilder` 的签名需求。字段扩展走 ADR，不破坏已有字段。**

------

## 8. `Profile`


```
namespace loom {

struct Profile {
    std::unique_ptr<SyncPolicy>        sync;
    std::unique_ptr<LifetimePolicy>    lifetime;
    std::unique_ptr<SubmitPolicy>      submit;
    std::unique_ptr<BackendPolicy>     backend;
    std::unique_ptr<AllocatorPolicy>   allocator;
    std::unique_ptr<CullPolicy>        cull;
    std::unique_ptr<CommandPoolPolicy> command_pool;
    std::unique_ptr<PresentPolicy>     present;

    static Profile Simple();
    static Profile Compatible();
    static Profile LargeScene();
    static Profile Expert();
};

} // namespace loom
```



**契约**：

- `Profile` 的所有权转移给 `Renderer`。`Renderer::create` 之后，使用者不得再持有 `Profile` 的成员指针。
- 策略点共 **8 个**（sync / lifetime / submit / backend / allocator / cull / command_pool / present）；预设组合见 `06-LOOM-CHOICE-POINTS.md` §2.9。
- `Profile` 是纯数据 struct，**自身不做校验**；兼容性矩阵（`06-LOOM-CHOICE-POINTS.md` §2.0）在 `Renderer::create` 与 `set_*_policy` 时校验，非法组合返回 `InvalidPolicyCombination`。
- `Profile::Simple()` / `Compatible()` / `LargeScene()` 当前会填入同步 / GPU 策略；`TimelineSyncPolicy` 会在设备支持时初始化为真实 Vulkan timeline semaphore，其余占位策略保持 CPU 行为；`Expert()` 的 8 个字段全为空，由使用者显式填充。
- `RecordingPolicy` / `VisibilityPolicy` 为暂缓项 [ADR-011]，不进入 `Profile`；可见性由 `CullPolicy` 承担。

------

## 9. 策略契约索引

策略的完整契约见 `06-LOOM-CHOICE-POINTS.md` 和对应的 `include/loom/policy/*.h`。本文档只列出**接口签名**和**与数据契约的依赖关系**。

策略接口的完整签名在实现阶段确定（§13.2）。`SyncPolicy` 的已冻结版本：

```
namespace loom {

class ExternalSemaphore;

// 每帧同步令牌，由策略拥有；在 destroyFrameSync() 之前有效
struct FrameSync {
    uint32_t frame_index = 0;
    uint64_t timeline_value = 0;
    NativeSemaphoreHandle signal_semaphore = nullptr;
    NativeSemaphoreHandle wait_semaphore = nullptr;
};

// submitAndSignal() 返回的可等待值：timeline 或外部信号量
struct FrameSignal {
    uint64_t timeline_value = 0;
    NativeSemaphoreHandle semaphore = nullptr;
};

class SyncPolicy {
public:
    virtual ~SyncPolicy() = default;

    // 06 §2.10：每个策略类必须提供 name()
    virtual const char* name() const noexcept = 0;

    virtual Expected<FrameSync, Error> createFrameSync(uint32_t frame_index) = 0;
    virtual void destroyFrameSync(FrameSync& frame_sync) noexcept = 0;

    virtual Expected<FrameSignal, Error> submitAndSignal(FrameSync& frame_sync) = 0;
    virtual void waitForFrame(const FrameSync& frame_sync) = 0;

    virtual bool supportsTimeline() const noexcept = 0;
    virtual bool supportsExternalInjection() const noexcept = 0;
};

// policy/SyncPolicy.h 只前向声明 ExternalSemaphore；使用外部同步时必须同时
// include loom/ExternalSemaphore.h。具体实现定义在 src/policy/SyncPolicies.cpp。
std::unique_ptr<SyncPolicy> createExternalSyncPolicy(ExternalSemaphore& semaphore);

} // namespace loom
```

工厂返回的策略不拥有 `ExternalSemaphore`，构造时断言原生句柄非空；`notifyDestroyed()` 后 `createFrameSync` / `submitAndSignal` 返回 `VulkanCreationFailed`，`waitForFrame` 是空操作（外部系统自己等待）。`TimelineSyncPolicy` 在设备支持 timeline semaphore 时由 `Renderer` 注入设备并分配真实信号量；`FenceArraySyncPolicy` 由 `Renderer` 创建每帧 VkFence 数组，`fenceForSlot()` 提供给 `VulkanContext` 等待 / 提交。

`LifetimePolicy` 的已冻结版本：

```
namespace loom {

using LifetimeToken = uint64_t;

inline constexpr LifetimeToken kInvalidLifetimeToken = 0;

class LifetimePolicy {
public:
    virtual ~LifetimePolicy() = default;

    virtual const char* name() const noexcept = 0;
    virtual bool isAutomatic() const noexcept { return false; }

    // acquire 返回的 token 在 retire 之前有效；token 由策略生成，保证唯一
    virtual Expected<LifetimeToken, Error> acquire() = 0;

    // 停止框架使用该 token，并把 deleter 推入 deletion_queue
    virtual Expected<void, Error> retire(LifetimeToken token,
                                         DeletionQueue& deletion_queue,
                                         std::function<void()> deleter) = 0;

    // 引用计数策略：增加 / 减少引用；最后一个 release 才推入 deleter
    virtual Expected<void, Error> retain(LifetimeToken token);
    virtual Expected<void, Error> release(LifetimeToken token,
                                          DeletionQueue& deletion_queue,
                                          std::function<void()> deleter);

    // 只销毁 retire_value <= gpu_timeline_value 的资源
    virtual void collectGarbage(DeletionQueue& deletion_queue,
                                uint64_t gpu_timeline_value) = 0;
};

// 具体实现定义在 src/policy/LifetimePolicies.cpp
std::unique_ptr<LifetimePolicy> createAutoLifetimePolicy();
std::unique_ptr<LifetimePolicy> createManualLifetimePolicy();
std::unique_ptr<LifetimePolicy> createRefCountLifetimePolicy();

} // namespace loom
```

`acquire` / `retire` 的 token 由策略生成；对未知或已 retire 的 token 调用 `retire` 返回 `InvalidLifetimeToken`。自动与手动策略共用 token 跟踪机制，区别是 retire 时机：前者由框架（Renderer 的依赖分析）决定，后者由使用者显式调用。`RefCountLifetimePolicy` 实现 `retain` / `release`：`acquire` 创建 count=1 的 token，最后一个 `release` 才把 deleter 推入 `DeletionQueue`；`retire` 等价于释放一个引用。`ResourceManager` 现在在资源退休时通过 `LifetimePolicy::acquire` / `retire` 路由；`RefCountLifetimePolicy` 的单次 retire 已接入，但 `retain` / `release` 的共享引用语义仍不用于 `Texture` / `Buffer`。

`CullPolicy` 的已冻结版本：

```
namespace loom {

class CullPolicy {
public:
    virtual ~CullPolicy() = default;

    virtual const char* name() const noexcept = 0;

    // 返回输入顺序的可见索引；先清空 visible_indices
    virtual void cull(std::span<const RenderItem> items,
                      const FrameContext& frame,
                      const FrameParams& params,
                      std::vector<uint32_t>& visible_indices) = 0;

    virtual bool requiresGpuBackend() const noexcept { return false; }
};

// 具体实现定义在 src/policy/CullPolicies.cpp
std::unique_ptr<CullPolicy> createNoneCullPolicy();
std::unique_ptr<CullPolicy> createFrustumCullPolicy();

} // namespace loom
```

`createFrustumCullPolicy()` 返回的策略用 `projection_matrix * view_matrix` 提取 6 个裁剪平面；`bounds` 无效的 item 保守保留。可见集以索引输出，调用方复用缓冲，避免每帧复制 `RenderItem`。`GpuCullPolicy` 需要 compute pass，待后端实现时补充。

剩余策略的接口签名（具体实现定义在 `src/policy/*.cpp`）：

```
namespace loom {

class BackendPolicy {
public:
    virtual ~BackendPolicy() = default;
    virtual const char* name() const noexcept = 0;
    virtual bool supportsComputePasses() const noexcept = 0;
    virtual bool supportsSubpassInput() const noexcept = 0;
    virtual bool supportsDynamicRendering() const noexcept = 0;
};

enum class AllocationKind : uint8_t { Buffer, Image };

struct ImageAllocationDesc {
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t depth = 1;
    uint32_t mip_levels = 1;
    uint32_t array_layers = 1;
    uint32_t format = 0;  // VkFormat
    uint32_t usage = 0;   // VkImageUsageFlags
};

struct AllocationRequest {
    AllocationKind kind = AllocationKind::Buffer;
    uint64_t size_bytes = 0;
    uint64_t alignment = 1;
    uint32_t usage_flags = 0;        // VkBufferUsageFlags
    uint32_t memory_properties = 0;  // VkMemoryPropertyFlags
    ImageAllocationDesc image;
};

struct Allocation {
    AllocationKind kind = AllocationKind::Buffer;
    void*    handle = nullptr;      // VkBuffer / VkImage when GPU-backed
    void*    memory = nullptr;      // VkDeviceMemory
    void*    allocation = nullptr;  // backend allocation handle (VMA)
    void*    mapped = nullptr;
    uint64_t size_bytes = 0;
    uint64_t alignment = 1;
};

class AllocatorPolicy {
public:
    virtual ~AllocatorPolicy() = default;
    virtual const char* name() const noexcept = 0;
    virtual Expected<Allocation, Error> allocate(const AllocationRequest&) = 0;
    virtual void free(Allocation&) noexcept = 0;
    virtual bool supportsExternalMemory() const noexcept = 0;
    virtual bool supportsGpuAllocation() const noexcept { return false; }
};

// `VmaAllocatorPolicy` 在 `Renderer::create` 时 attach 到 `VulkanContext` 的
// VmaAllocator；attach 后 `supportsGpuAllocation()` 为 true。`kind == Buffer`
// 返回 `handle == VkBuffer` 的 GPU buffer，`kind == Image` 返回
// `handle == VkImage` 的图像。`VulkanContext::createBuffer` / `createImage`
// 会把对应分配路由到 `Profile::allocator`；未 attach 时退回对齐堆分配（仅 buffer）。

using CommandPoolToken = uint64_t;
inline constexpr CommandPoolToken kInvalidCommandPoolToken = 0;

class CommandPoolPolicy {
public:
    virtual ~CommandPoolPolicy() = default;
    virtual const char* name() const noexcept = 0;
    virtual Expected<CommandPoolToken, Error> acquire(uint32_t frame_index) = 0;
    virtual void markSubmitted(CommandPoolToken token, uint64_t retire_value) noexcept = 0;
    virtual Expected<void, Error> reset(CommandPoolToken token,
                                        uint64_t gpu_timeline_value) = 0;
    virtual void release(CommandPoolToken token) noexcept = 0;
};

enum class PresentMode : uint8_t { Fifo, FifoRelaxed, Mailbox, Immediate };

class PresentPolicy {
public:
    virtual ~PresentPolicy() = default;
    virtual const char* name() const noexcept = 0;
    virtual PresentMode preferredMode() const noexcept = 0;
    virtual PresentMode resolveMode(
        std::span<const PresentMode> supported) const noexcept = 0;
    virtual uint32_t frameRateLimit() const noexcept = 0;
};

std::unique_ptr<BackendPolicy> createDynamicRenderingBackend();
std::unique_ptr<BackendPolicy> createLegacyRenderPassBackend();
std::unique_ptr<AllocatorPolicy> createVmaAllocatorPolicy();
std::unique_ptr<AllocatorPolicy> createCustomAllocatorPolicy();
std::unique_ptr<AllocatorPolicy> createExternalMemoryPolicy();
std::unique_ptr<CommandPoolPolicy> createPerFrameCommandPool();
std::unique_ptr<CommandPoolPolicy> createPerThreadCommandPool();
std::unique_ptr<CommandPoolPolicy> createPerPassCommandPool();
std::unique_ptr<PresentPolicy> createVSyncPresentPolicy();
std::unique_ptr<PresentPolicy> createMailboxPresentPolicy();
std::unique_ptr<PresentPolicy> createFixedRatePresentPolicy(uint32_t frames_per_second);
std::unique_ptr<PresentPolicy> createUnlimitedPresentPolicy();

} // namespace loom
```

| 策略接口            | 定义位置                       | 依赖的数据契约                           | 契约测试                                       | 契约条款数 |
| ------------------- | ------------------------------ | ---------------------------------------- | ---------------------------------------------- | ---------- |
| `SyncPolicy`        | `policy/SyncPolicy.h`         | `FrameContext`、`ExternalSemaphore`      | `test/contract/SyncPolicyContract.h`         | 8          |
| `LifetimePolicy`    | `policy/LifetimePolicy.h`     | `DeletionQueue`、`FrameContext`          | `test/contract/LifetimePolicyContract.h`     | 7          |
| `SubmitPolicy`      | `policy/SubmitPolicy.h`       | `SubmitContext`、`RenderItem`、`Material` | `test/contract/SubmitPolicyContract.h`       | 7          |
| `BackendPolicy`     | `policy/BackendPolicy.h`      | `RenderGraph`、`PassBuilder`             | `test/contract/BackendPolicyContract.h`      | 3          |
| `AllocatorPolicy`   | `policy/AllocatorPolicy.h`    | 无                                       | `test/contract/AllocatorPolicyContract.h`    | 3          |
| `CullPolicy`        | `policy/CullPolicy.h`         | `RenderItem`、`FrameContext`、`FrameParams` | `test/contract/CullPolicyContract.h`         | 4          |
| `CommandPoolPolicy` | `policy/CommandPoolPolicy.h` | `FrameContext`                           | `test/contract/CommandPoolPolicyContract.h` | 3          |
| `PresentPolicy`     | `policy/PresentPolicy.h`      | `Window`、`SwapChain`（内部）            | `test/contract/PresentPolicyContract.h`      | 3          |

`createTimelineSyncPolicy()` / `createFenceArraySyncPolicy()` 现在会返回可由 `Renderer` 绑定设备的 Vulkan 实现；`createGpuDrivenSubmitPolicy()` / `createGpuCullPolicy()` 在 compute 后端可用时走 GPU 路径（compute 剔除 + indirect draw），否则保留 CPU fallback。工厂签名不变。

`GpuDrivenSubmitPolicy` 会把连续且共享同一 mesh / material（以及索引类型）的 item 合并为一次 indirect draw；仅当材质未声明逐 item transform binding（`Material::declaresUniform` 为 false）时启用，否则退回逐 item 提交以保证 `world_transform` 正确。

**每份 `test/contract/\*.h` 内部维护"契约条款编号 → TEST 名"的映射**，CI 检查条款数与测试项数一致。

------

## 10. 契约条款 → 契约测试 映射表

| 契约条款                                                   | 位置 | 测试文件                                   | 测试项名                              |
| ---------------------------------------------------------- | ---- | ------------------------------------------ | ------------------------------------- |
| `MeshData::validate` 拒绝 stride 不对齐                    | §1.4 | `test/contract/MeshDataContract.h`       | `RejectsUnalignedStride`              |
| `MeshData::validate` 拒绝 index 越界                       | §1.4 | 同上                                       | `RejectsOutOfRangeIndex`              |
| `fromInterleaved` 在 `sizeof(V) == stride` 时零拷贝       | §1.5 | 同上                                       | `ZeroCopyWhenSizeMatches`             |
| `fromInterleaved` 在 `sizeof(V) > stride` 时返回空        | §1.5 | 同上                                       | `EmptyWhenSizeExceedsStride`          |
| `MeshData` 从 `fromPositions` 构造后通过验证              | §1.5 | 同上                                       | `MeshDataFromPositionsValidates`      |
| `BoundingBox` 默认构造为空盒                              | §1.3 | `test/contract/BoundingBoxContract.h`      | `BoundingBoxDefaultIsEmpty`           |
| `BoundingBox::fromPositions` 计算 min/max                 | §1.3 | 同上                                       | `BoundingBoxFromPositionsComputesMinMax` |
| `transformBounds` 变换后重新计算 AABB                     | §1.3 | 同上                                       | `BoundingBoxTransformRecomputesAabb`  |
| `transformBounds` 对空盒返回空盒                          | §1.3 | 同上                                       | `BoundingBoxTransformEmptyStaysEmpty` |
| `geometry::makeTriangle` 返回 `Expected` 且默认带法线/UV | §1.6 | `test/contract/BuiltinMeshesContract.h`  | `TriangleDefaultsToNormalsAndTexcoords`   |
| `importObj` 缺文件返回 `MeshFileNotFound`                 | §1.7 | `test/contract/MeshImporterContract.h`    | `MissingFileReturnsNotFound`          |
| `importObj` 三角化四边形                                  | §1.7 | 同上                                       | `ImportsTriangulatedQuad`             |
| `importObj` 关闭三角化时拒绝多边形                        | §1.7 | 同上                                       | `RejectsPolygonsWhenTriangulationDisabled` |
| `importObj` 默认不导入 UV                                | §1.7 | 同上                                       | `DefaultImportOmitsTexcoords`         |
| `importObj` 按选项导入 UV                                | §1.7 | 同上                                       | `ImportsTexcoordsWhenRequested`       |
| `importGLTF` 缺文件返回 `MeshFileNotFound`               | §1.8 | `test/contract/GltfImporterContract.h`     | `MissingFileReturnsNotFound`          |
| `importGLTF` 导入三角网格                                | §1.8 | 同上                                       | `ImportsTriangle`                     |
| `importGLTF` 按选项导入 UV                               | §1.8 | 同上                                       | `ImportsTexcoordsWhenRequested`       |
| `importGLTF` 可选跳过节点变换                            | §1.8 | 同上                                       | `CanSkipNodeTransforms`               |
| `importTexture` 缺文件返回 `TextureFileNotFound`          | §1.9 | `test/contract/ImageImporterContract.h`   | `MissingFileReturnsNotFound`          |
| `importSkinnedGLTF` 缺文件返回 `MeshFileNotFound`       | §1.10 | `test/contract/SkinnedGltfImporterContract.h` | `MissingFileReturnsNotFound`        |
| `importSkinnedGLTF` 导入 joints 与动画                  | §1.10 | 同上                                       | `ImportsJointsAndAnimation`           |
| `importGltfScene` 缺文件返回 `MeshFileNotFound` | §1.11 | `test/contract/GltfSceneImporterContract.h` | `MissingFileReturnsNotFound` |
| `importGltfScene` 导入材质、纹理、sampler 与 tangent | §1.11 | 同上 | `ImportsMaterialTexturesAndTangents` |
| `importGltfSceneGraph` 缺文件返回 `MeshFileNotFound` | §1.12 | `test/contract/GltfSceneGraphImporterContract.h` | `MissingFileReturnsNotFound` |
| `importGltfSceneGraph` 保留节点层级与局部变换 | §1.12 | 同上 | `PreservesNodeHierarchyAndLocalTransforms` |
| `detectImportFormat` 识别 OBJ / GLB / PNG / KTX / PPM / 大写扩展名 / 未知 | §1.13 | `test/contract/ImportDispatcherContract.h` | `DetectsObjFromExtension` / `DetectsGlbFromMagic` / `DetectsPngFromMagic` / `DetectsKtxFromMagic` / `DetectsPpmFromMagic` / `DetectsUppercaseExtension` / `DetectsUnknownFormat` |
| `detectImportFormat` 使用文本 glTF JSON 启发式 | §1.13 | 同上 | `DetectsGltfJsonFromContent` |
| `importMesh` 分发 OBJ / GLB 并映射选项 | §1.13 | 同上 | `ImportsObjMesh` / `ImportsGlbMesh` / `MapsMeshOptions` |
| `detectImportFormat` / `importMesh` 在扩展名与 magic 冲突时以 magic 为准 | §1.13 | 同上 | `MagicOverridesExtension` |
| `importMesh` 拒绝非网格格式与缺文件 | §1.13 | 同上 | `ImportMeshRejectsNonMeshFormat` / `ImportMeshMissingFileReturnsNotFound` |
| `importTexture` 自动分发 KTX | §1.9 / §1.13 | 同上 | `ImportTextureDispatchesKtx` / `ImportTextureUsesMagicForKtx` |
| `importTexture` 输出 RGBA8 与正确尺寸                     | §1.9 | `test/contract/ImageImporterContract.h`   | `ImportsPpmAsRgba8`                   |
| `geometry::makeCube` 使用逐面法线                      | §1.6 | 同上                                       | `CubeHasPerFaceNormals`               |
| `geometry::makePlane` 网格与 UV | §1.6 | `test/contract/BuiltinMeshesContract.h` | `PlaneHasGridAndTexcoords` |
| `geometry::makeCircle` 扇形拓扑 | §1.6 | 同上 | `CircleHasFanTopology` |
| `geometry::makeSphere` 拓扑与包围盒 | §1.6 | 同上 | `SphereHasExpectedTopology` |
| `geometry::makeCylinder` / `makeCone` 校验 | §1.6 | 同上 | `CylinderAndConeValidate` |
| `geometry` 非法选项返回字段级 `GeometryError` | §1.6 | 同上 | `InvalidOptionsReturnFieldSpecificErrors` |
| `geometry::PrimitiveSpec` / `primitiveType` 映射 | §1.6 | 同上 | `PrimitiveTypeMatchesVariantAlternative` |
| `geometry::makePrimitive` 分发 variant | §1.6 | 同上 | `UnifiedFactoryDispatchesVariant` |
| `geometry::makePrimitive` 报告非法字段 | §1.6 | 同上 | `UnifiedFactoryReportsInvalidFields` |
| `geometry::makeQuad` 恒为单格 | §1.6 | 同上 | `QuadIsExactlyOneCell` |
| `geometry::makeTorus` 拓扑与包围盒 | §1.6 | 同上 | `TorusHasExpectedTopologyAndBounds` |
| `Camera::setPerspective` 设置投影矩阵                     | §4.2 | `test/contract/CameraContract.h`           | `CameraPerspectiveSetsProjection`     |
| `Camera::lookAt` 设置视图与位置                           | §4.2 | 同上                                       | `CameraLookAtSetsViewAndPosition`     |
| `Camera::viewProjection` 等于 `projection * view`          | §4.2 | 同上                                       | `ViewProjectionCombinesMatrices`      |
| `MaterialDesc` 缺 shader 时 `create_material` 失败         | §2.1 | `test/contract/MaterialDescContract.h`   | `FailsWhenShaderMissing`              |
| `MaterialDesc` binding 重复时失败                          | §2.1 | 同上                                       | `FailsOnDuplicateBinding`             |
| `MaterialDesc` 细分阶段未成对时失败                        | §2.1 | 同上                                       | `FailsOnUnpairedTessellationStages`   |
| `MaterialDesc` patch 控制点非法时失败                      | §2.1 | 同上                                       | `FailsOnZeroPatchControlPoints`       |
| `MaterialDesc` shader 路径去重                             | §2.1 | 同上                                       | `SharesShaderModuleByPath`            |
| `Material::setTexture` 未声明 binding 时失败             | §3.3 | `test/contract/MaterialContract.h`        | `SetTextureRejectsUndeclaredBinding`  |
| `Material::setUniform` 未声明 binding 时失败             | §3.3 | 同上                                       | `SetUniformRejectsUndeclaredBinding`  |
| `Material::setUniform` 数据长度不符时失败                | §3.3 | 同上                                       | `SetUniformRejectsWrongSize`          |
| `Material::setStorage` 未声明 binding 时失败             | §3.3 | 同上                                       | `SetStorageRejectsUndeclaredBinding`  |
| `Material::setStorage` 记录 buffer 绑定                  | §3.3 | 同上                                       | `SetStorageRecordsBufferBinding`      |
| `Material::setPushConstants` 需声明 range 且校验长度     | §3.3 | 同上                                       | `PushConstantsCopyAndValidateSize`    |
| `Mesh` 的数量与包围盒来自 `MeshData`                     | §3.3 | `test/contract/MeshContract.h`            | `CountsAndBoundsMatchMeshData`        |
| `RenderItem` 默认为空句柄与单位变换                      | §3.1 | `test/contract/RenderItemContract.h`      | `DefaultsAreEmptyAndIdentity`         |
| `FrameParams` 默认单位矩阵与零值                         | §4.3 | 同上                                       | `DefaultsAreIdentity`                 |
| `ResourceView` 从 `OwnedResource` 构造                     | §5.3 | `test/contract/ResourceHandleContract.h` | `ViewFromOwner`                       |
| `ResourceView` 默认构造为空视图                           | §5.3 | 同上                                       | `EmptyViewIsFalse`                    |
| `OwnedResource` 析构推入 `DeletionQueue`                   | §5.2 | 同上                                       | `DestructorPushesToQueue`             |
| `OwnedResource` 移动后源对象为空                           | §5.2 | 同上                                       | `MovedFromIsEmpty`                    |
| `OwnedResource` 在 manager 过期时不崩溃                    | §5.2 | 同上                                       | `ExpiredManagerNoCrash`               |
| `BorrowedResource` 析构不销毁 T                            | §5.4 | 同上                                       | `BorrowedDoesNotDestroy`              |
| `BorrowedResource` 移动后源对象为空                       | §5.4 | 同上                                       | `BorrowedMoveClearsSource`            |
| `DeletionQueue::process` 只处理 `retire_value <= timeline` | §5.5 | 同上                                       | `ProcessRespectsTimeline`             |
| `DeletionQueue` 并发 push 安全                             | §5.5 | 同上                                       | `ConcurrentPushSafe`                  |
| `ExternalSemaphore::notifyDestroyed` 后不再访问           | §5.6 | 同上                                       | `NotifyDestroyedStopsAccess`          |
| `Window::create` 对 0 尺寸返回 `PlatformInitFailed`        | §4.1 | `test/contract/WindowContract.h`          | `WindowCreateRejectsZeroSize`         |
| `Window` 创建后报告非零 framebuffer 尺寸与有效 handle      | §4.1 | 同上                                       | `WindowCreateReportsFramebufferSize`  |
| `Window` 移动后源对象为空、目标保留 handle                 | §4.1 | 同上                                       | `WindowMovePreservesHandle`           |
| `pollEvents` 更新 framebuffer 尺寸                        | §4.1 | 同上                                       | `WindowResizeUpdatesFramebufferSize`  |
| `isOpen` 在 close 后返回 `false`                          | §4.1 | 同上                                       | `WindowCloseSetsNotOpen`              |
| `Renderer::draw` 等价于 `submit` 的单 item 版本            | §6.1 | `test/contract/RendererContract.h`        | `DrawEquivalentToSubmitSingle`        |
| `Renderer::createTexture` 上传像素并校验尺寸               | §6.1 | 同上                                       | `CreateTextureUploadsPixels`          |
| `Renderer::submit` 对无效 bounds 自动补全                  | §6.1 | 同上                                       | `SubmitFillsInvalidBounds`            |
| `Renderer::set_*_policy` 帧中间调用返回错误                | §6.1 | 同上                                       | `SetPolicyRejectedMidFrame`           |
| `Renderer::set_*_policy` 非法组合返回错误                  | §6.1 | 同上                                       | `SetPolicyRejectedInvalidCombination` |
| `Renderer::set_camera` 后 `FrameParams` 使用相机矩阵       | §6.1 | 同上                                       | `CameraInformsFrameParams`            |
| `NoneCullPolicy` 保留全部 item                          | §9、06 §2.6 | `test/contract/CullPolicyContract.h`     | `NoneCullReturnsAll`                  |
| `FrustumCullPolicy` 剔除视锥外 item                     | §9、06 §2.6 | 同上                                       | `FrustumCullsItemBehindCamera` / `FrustumCullsItemOutsideSide` |
| `FrustumCullPolicy` 使用 `FrameParams` 的相机矩阵       | §9、06 §2.6 | 同上                                       | `FrustumUsesFrameParamsCamera`        |
| `CullPolicy` 不修改输入 items                           | §9、06 §2.6 | 同上                                       | `DoesNotModifyInput`                  |
| `bindMaterial` 同时绑定 pipeline 与 descriptor           | §4.5 | `test/contract/CommandBufferContract.h`  | `BindMaterialBindsPipeline`           |
| compute pass 绑定材质并 dispatch 写 storage buffer        | §4.5 | `test/contract/RendererContract.h`        | `ComputePassWritesStorageBuffer`      |
| Vulkan buffer 经 `AllocatorPolicy` 分配                    | §9   | 同上                                       | `VulkanBuffersUseAllocatorPolicy`     |
| 共享材质逐 draw 使用独立 uniform 切片                     | §3.3 | 同上                                       | `SharedMaterialUsesPerDrawUniformSlices` |
| 公开头文件不存在 `CommandBuffer::bindPipeline`           | §4.5 | 同上                                       | `NoSeparatePipelineBinding`           |
| `RenderGraph::execute` 前必须 `compile`                    | §7.2 | `test/contract/RenderGraphContract.h`    | `ExecuteRequiresCompile`              |
| `RenderGraph::compile` 检测依赖循环                        | §7.2 | 同上                                       | `DetectsDependencyCycle`              |
| 两帧之间 `addPass` 触发下一次 `begin_frame` 重新编译      | §7.2 | 同上                                       | `ModifyBetweenFramesTriggersRecompile` |
| `writeSwapchain()` 每图恰好一个输出                       | §7.1、§7.2 | `test/contract/RenderGraphContract.h` | `RequiresSingleSwapchainOutput`       |
| `writeSwapchain()` 零输出 / 多输出在 `compile` 失败       | §7.2 | 同上                                       | `RejectsMissingSwapchainOutput` / `RejectsDuplicateSwapchainOutput` |
| `exportDot` / `exportJson` 包含 swapchain 汇点与 present 边 | §7.1、§7.2 | 同上                                     | `ExportContainsSwapchainSink`         |
| `Profile` 非法组合在 `create` 时返回错误                   | §8   | `test/contract/ProfileContract.h`         | `RejectsInvalidCombination`           |
| `SubmitPolicy` 把 `world_transform` 写入逐 item binding     | §3.1、06 §2.3 | `test/contract/SubmitPolicyContract.h` | `SubmitPolicyWritesWorldTransform` |
| `SubmitPolicy` 优先绑定 `override_material`                | §7.0、06 §2.3 | 同上                                       | `SubmitPolicyHonorsMaterialOverride`  |
| `submitItems(override)` 不改变 items 集合                 | §7.1 | 同上                                       | `SubmitItemsKeepsItemSet`             |
| `world_transform` 写入覆盖材质的逐 item binding            | §7.1、§3.1 | 同上                                       | `OverrideWritesPerItemBinding`        |
| 覆盖材质未声明逐 item binding 时跳过并警告                 | §7.1、§3.1 | 同上                                       | `OverrideWithoutBindingWarns`         |
| `ResourceView` 从 `BorrowedResource` 构造                   | §5.3、§5.4 | `test/contract/ResourceHandleContract.h` | `ViewFromBorrowed`                    |
| `ResourceView` 从 `SharedResource` 构造                     | §5.3、§5.4 | 同上                                       | `ViewFromShared`                      |
| `ExternalSemaphore::create` 包装原生句柄                    | §5.6 | 同上                                       | `ExternalSemaphoreCreateWrapsHandle`  |
| 回调内可安全调用 `notifyDestroyed`                         | §5.6 | 同上                                       | `CallbackMayDestroySemaphore`         |
| `ExternalSemaphore::create` 拒绝空句柄                      | §5.6 | 同上                                       | `ExternalSemaphoreRejectsNullHandle`  |
| `onFrameSubmitted` 再次设置时替换回调                       | §5.6 | 同上                                       | `OnFrameSubmittedReplacesCallback`    |
| `ExternalSyncPolicy` 只借用 `ExternalSemaphore`             | §5.6、06 §2.1 | `test/contract/SyncPolicyContract.h` | `ExternalSyncPolicyBorrowsSemaphore` |
| `SyncPolicy::createFrameSync` 令牌在 `destroyFrameSync` 前有效 | §9、06 §2.1 | 同上 | `CreateFrameSyncReturnsValidToken` |
| `SyncPolicy::submitAndSignal` 返回可等待值                 | §9、06 §2.1 | 同上 | `SubmitAndSignalReturnsWaitableValue` |
| `destroyFrameSync` 清除令牌                                | §9、06 §2.1 | 同上 | `DestroyFrameSyncClearsToken` |
| `waitForFrame` 在 `submitAndSignal` 之后调用               | §9、06 §2.1 | 同上 | `WaitForFrameAfterSubmit` |
| `ExternalSyncPolicy` 不销毁外部信号量                      | §5.6、06 §2.1 | 同上 | `ExternalSyncPolicyDoesNotDestroySemaphore` |
| `LifetimePolicy::acquire` 返回唯一 token                   | §9、06 §2.2 | `test/contract/LifetimePolicyContract.h` | `AcquireReturnsUniqueTokens` |
| `retire` 安排延迟删除                                      | §9、06 §2.2 | 同上 | `RetireSchedulesDeletion` |
| 未知或重复 `retire` 返回 `InvalidLifetimeToken`            | §9、06 §2.2 | 同上 | `RetireUnknownTokenFails` / `RetireTwiceFails` |
| `collectGarbage` 只销毁越过 retire_value 的资源             | §9、06 §2.2 | 同上 | `CollectGarbageRespectsTimeline` |
| `RefCountLifetimePolicy` 最后一个 release 才删除           | §9、06 §2.2 | 同上 | `RefCountRetainsUntilLastRelease` |
| `RefCountLifetimePolicy` 拒绝未知 token                     | §9、06 §2.2 | 同上 | `RefCountRejectsUnknownTokens` |
| `RefCountLifetimePolicy::retire` 释放一个引用              | §9、06 §2.2 | 同上 | `RefCountRetireDropsOneReference` |
| 策略契约 ①–⑧ / ①–⑦ / 等                                    | §9   | 见各策略测试文件                           | 见各文件                              |

------

## 11. 与 Hello World 文档的对应关系

`04-LOOM-HELLOWORLD.md` 的 §3 "API 引用表"中每个 API，在本文档中的定义位置：

| Hello World 中的 API                                         | 本文档定义位置 |
| ------------------------------------------------------------ | -------------- |
| `App::create` / `create_mesh` / `create_material` / `draw` / `run` | §6.2           |
| `Window::create(WindowDesc)` / `isOpen` / `pollEvents`     | §4.1           |
| `Renderer::create(Window&, Profile) -> Expected<Renderer, Error>` | §6.1       |
| `Renderer::createHeadless(width, height, Profile) -> Expected<Renderer, Error>` | §6.1 |
| `Renderer::create_mesh(MeshData) -> Expected<MeshOwner, Error>` | §6.1        |
| `Renderer::create_material(MaterialDesc) -> Expected<MaterialOwner, Error>` | §6.1 |
| `Renderer::draw(MeshHandle, MaterialHandle)`                 | §6.1           |
| `Renderer::draw(MeshHandle, MaterialHandle, const glm::mat4&)` | §6.1           |
| `Renderer::submit(std::span<const RenderItem>)`              | §6.1           |
| `Renderer::begin_frame() -> FrameContext`                    | §6.1           |
| `Renderer::end_frame()`                                      | §6.1           |
| `Renderer::set_submit_policy(...)`                           | §6.1           |
| `Renderer::graph() -> RenderGraph&`                          | §6.1           |
| `RenderGraph::clear()` / `addPass` / `execute` / `exportDot` | §7.2           |
| `MaterialDesc`                                               | §2.1           |
| `MeshData` / `VertexLayout` / `mesh_data::fromPositions` / `fromInterleaved` | §1             |
| `geometry::makeTriangle()` / `makeCube()` / `makePrimitive(PrimitiveSpec)` | §1.6           |
| `FrameContext::elapsedTime()` / `timelineValue()` / `swapchainImageIndex()` | §4.4           |
| `Profile::Simple()` / `PresentPolicy` / `SubmitPolicy`       | §8 + §9        |

**反向说明**：本文档定义的以下类型**不出现在 Hello World 中**，它们服务于 `LargeScene` profile 和高级用法，验收样本在 `08-LOOM-LARGESCENE.md`（当前为可编译子集；G1 ~ G6 已关闭）：

- `ExternalSemaphore`（外部同步）
- `BorrowedResource` / `SharedResource`（外部借用 / 引用计数）
- `DeletionQueue` 的直接使用（框架内部使用，使用者通常不直接调用）
- （暂缓项）`RecordingPolicy` / `VisibilityPolicy` [ADR-011]
- `Camera` 的显式使用（Hello World 用默认相机，`LargeScene` 会用 `set_camera`）

------

## 12. 错误处理总览

| API                                    | 失败情况                  | 返回类型                         | 错误码                                    |
| -------------------------------------- | ------------------------- | -------------------------------- | ----------------------------------------- |
| `Window::create`                       | GLFW 初始化/创建失败      | `Expected<Window, Error>`        | `PlatformInitFailed`                      |
| `Renderer::create`                     | 设备不满足要求            | `Expected<Renderer, Error>`      | `VulkanCreationFailed`                    |
| `Renderer::create`                     | 策略组合非法              | 同上                             | `InvalidPolicyCombination`                |
| `Renderer::create_mesh`                | `MeshData::validate` 失败 | `Expected<MeshOwner, Error>`     | `InvalidMesh*`                            |
| `Renderer::create_mesh`                | Vulkan 创建失败           | 同上                             | `VulkanCreationFailed`                    |
| `Renderer::create_material`            | shader 文件不存在         | `Expected<MaterialOwner, Error>` | `ShaderFileNotFound`                      |
| `Renderer::create_material`            | SPIR-V 非法               | 同上                             | `ShaderCompileFailed`                     |
| `Renderer::create_material`            | binding 重复              | 同上                             | `InvalidMaterialDuplicateBinding`         |
| `Renderer::create_material`            | shader 路径为空           | 同上                             | `InvalidMaterialMissingShader`            |
| `Renderer::set_*_policy`               | 策略组合非法              | `Expected<void, Error>`          | `InvalidPolicyCombination`                |
| `Renderer::set_*_policy`               | 帧中间调用                | 同上                             | `PolicyChangeMidFrame`                    |
| `Material::setTexture`                | binding 未声明            | `Expected<void, Error>`          | `InvalidMaterialBinding`                  |
| `Material::setUniform`                | binding 未声明            | 同上                             | `InvalidMaterialBinding`                  |
| `Material::setUniform`                | 数据长度与声明不符       | 同上                             | `InvalidMaterialUniformSize`              |
| `AllocatorPolicy::allocate`           | size 为 0 / alignment 非 2 的幂 | `Expected<Allocation, Error>` | `InvalidAllocationRequest`                 |
| `AllocatorPolicy::allocate`           | 底层分配失败             | 同上                             | `OutOfMemory`                             |
| `CommandPoolPolicy::reset`            | 未知 token / 跨线程 / GPU 未消费 / 未提交 | `Expected<void, Error>` | `CommandPoolInUse`                        |
| `RenderGraph::compile`                 | 依赖循环、资源未声明、swapchain 输出不是恰好一个 | `bool`（`false` 表示失败）       | 错误详情通过日志输出                      |
| `App::create`                          | 窗口/设备/策略失败        | `App`（**不返回 Expected**）     | 打印错误并退出                            |
| `App::create_mesh` / `create_material` | 同 `Renderer` 对应方法    | `MeshOwner` / `MaterialOwner`    | 打印错误并退出                            |

**契约**：所有 `Expected<T, Error>` 返回的 `Error::message` 必须包含**足够定位问题**的信息（文件路径、Vulkan 错误码、binding 编号等）。

------

## 13. 待定项

### 13.1 已定义最小版本，后续扩展走 ADR

以下类型在本文档中已给出**最小定义**，满足当前 API 签名需求。后续字段扩展走 ADR，**不破坏已有字段**：

| 类型                                       | 当前位置 | 待扩展内容                                             |
| ------------------------------------------ | -------- | ------------------------------------------------------ |
| `MaterialDesc`                             | §2.1     | stencil 状态、多边形模式、tessellation 配置            |
| `TextureDesc` / `DepthDesc` / `BufferDesc` | §7.3     | `BufferDesc::usage_flags` 的位定义、纹理 view 类型     |
| `Camera`                                   | §4.2     | 正交投影、视锥体查询、包围盒                           |
| `CommandBuffer`                            | §4.5     | 更细粒度的绑定接口（如 storage buffer、push constant） |
| `Error::Code`                              | §5.1     | 更多细分错误码                                         |

### 13.2 真正待定（不影响公开 API 形状）

以下内容在本文档中**不定义**，只影响实现细节，不影响头文件形状：

- `ResourceManager` 的内部数据结构（哈希表 / 池 / 其他）；其最小内部接口见 §5.5，不进入 `Loom.h`
- `DeletionQueue` 的内部实现（无锁队列 / 加锁 vector）
- `RenderGraph` 的依赖分析算法（DFS / 拓扑排序 / 其他）
- 屏障插入的具体策略（保守 / 精确）
- 策略接口的完整签名（见 `06-LOOM-CHOICE-POINTS.md` 和各 `policy/*.h`）

**冻结纪律**：13.1 中的类型在扩展后**必须回写本文档并走 ADR**。13.2 中的内容在实现阶段确定后，如果影响了公开 API 形状，同样必须回写本文档。

### 13.3 LargeScene 验收暴露的公开 API 缺口（已清零）

`08-LOOM-LARGESCENE.md` §11 在编写验收样本时暴露了以下缺口。它们**影响公开 API 或 shader ABI**，必须在冻结前关闭；完整描述与建议见该文档 §11。**G1 ~ G6 均已关闭。**

| 编号 | 缺口 | 阻塞范围 | 建议 |
| --- | --- | --- | --- |
| **G1（已关闭）** | 逐实例 `model` 的 shader / `SubmitPolicy` 约定未写入契约 | — | 已由 `06` §2.3 + 本文档 §3.1 明确：默认 binding 1，策略写入 `world_transform`；契约测试 `SubmitPolicyWritesWorldTransform` |
| **G2（已关闭）** | `LargeScene` 是否注入默认 forward pass；`requires_depth` 是否适用 | — | 已由本文档 §2.1 / `06` §2.9 明确：Simple / Compatible / LargeScene 注入，Expert 不注入 |
| **G3（已关闭）** | `BorrowedResource` / `SharedResource` 没有到 `ResourceView<T>` 的转换或注册入口 | — | ADR-012 Accepted：`ResourceView<T>` 可从两种包装构造；视图不拥有底层对象 |
| **G4（已关闭）** | `ExternalSemaphore` 无构造 / 注入 `ExternalSyncPolicy` 的路径 | — | ADR-013 Accepted：`ExternalSemaphore::create` + `createExternalSyncPolicy(ExternalSemaphore&)`；需 `ManualLifetimePolicy` |
| **G5（已关闭）** | 自定义图无 swapchain 输出声明 | — | ADR-014 Accepted：`PassBuilder::writeSwapchain()`；每图恰好一个输出，零/多输出 `compile()` 失败 |
| **G6（已关闭）** | `submitItems()` 不支持按 pass 过滤材质 | — | ADR-015 Accepted：`submitItems(override_material)` + `SubmitContext::override_material`；items 集合不变 |

------

## 14. 同步决议记录（2026-10-30）

本轮以本文档为唯一基准，对全部文档做了同步。影响公开 API 的决议已登记为 ADR-006 ~ ADR-019，摘要见 `adr/README.md`。D14 / D15 / D16 / D17 / D18 于 2026-10-31 追加（ADR-014 / ADR-015 / ADR-017 / ADR-018 / ADR-019 已拆为单条文件）。

| 决议 | 内容 | 影响位置 |
| ---- | ---- | -------- |
| D1 | `App` 的 `create*` 改为失败即退出，不返回 `Expected` | §5.1、§6.2、§12 |
| D2 | `DeletionQueue::push` 增加显式 `retire_value`；胶水层注入 `currentRetireValue` | §5.2、§5.5 |
| D3 | `SubmitPolicy` 通过 `SubmitContext` 接收 items，策略不接触 `Renderer` | §7.0、§9 |
| D4 | `RenderGraph::execute` 增加 `items` 参数；`PassBuilder` 句柄有效到 `clear()` | §7.1、§7.2 |
| D5 | `Material` 采用 `MaterialDesc`（声明）+ `set_*`（写）+ `bindings()`（已解析快照） | §2.1、§3.3 |
| D6 | 深度附件归 `RenderGraph`，`requires_depth` 仅对默认 forward pass 生效 | §2.1 |
| D7 | `Window` 不向 `Renderer` 通知 resize；`Renderer::begin_frame` 主动检测 | §4.1 |
| D8 | `Profile` 保留 8 个策略点；`RecordingPolicy` / `VisibilityPolicy` 暂缓 | §8、§9 |
| D9 | 补齐 `escapeHatch()`、`BoundingBox::fromPositions`、`InvalidMeshLayout`、`PlatformInitFailed` | §1.3、§4.5、§5.1 |
| D10 | 明确 §5.1 的四个例外，消除"所有失败 API 返回 Expected"的自相矛盾 | §1.5、§5.1、§7.2 |
| D11 | ADR-016：`SubmitPolicy` 将 `world_transform` 写入材质声明的逐 item binding（默认 1）；材质用 `MaterialDesc::uniform_buffers` 声明 | §3.1、06 §2.3、08 G1 |
| D12 | ADR-012：`ResourceView<T>` 可从 `BorrowedResource<T>` / `SharedResource<T>` 构造；视图不拥有底层对象 | §5.3、§5.4、08 G3 |
| D13 | ADR-013：`ExternalSemaphore::create` + `createExternalSyncPolicy(ExternalSemaphore&)`；策略只借用 | §5.6、06 §2.1、08 G4 |
| D14 | ADR-014：`PassBuilder::writeSwapchain()` 声明图的 swapchain 输出；每图恰好一个，零/多输出 `compile()` 失败 | §7.1、§7.2、§10、06 §2.9、08 G5 |
| D15 | ADR-015：`submitItems(override_material)` 按 pass 覆盖材质；`SubmitContext::override_material` 传递；items 集合不变 | §7.0、§7.1、06 §2.3、08 G6 |
| D16 | ADR-017：`bindMaterial` 同时绑定 pipeline 与 descriptor set；删除 `CommandBuffer::bindPipeline`；原生绑定走 `escapeHatch()` | §3.3、§4.5、§10 |
| D17 | ADR-018：成员函数 / 自由函数使用 camelCase；C++ 源/头文件使用 PascalCase；`Window` 与数据契约已迁移；其余契约按模块迁移 | §4.1、09、adr/README |
| D18 | ADR-019：长期门面 / 资源类使用 pimpl；值类型与每帧上下文不使用 owning pimpl；`Window` 已改为 `unique_ptr<Impl>` | §4.1、09、src/platform |
| D19 | ADR-020：策略实现不进入公开头文件；内置策略由 `create*Policy()` 返回 `unique_ptr<Interface>`，实现放 `src/policy` | §9、06 §2.10、adr/README |
| D20 | ADR-021：`Mesh` 暴露 `vertexLayout` / `vertexBuffer` / `indexBuffer`；`CommandBuffer` 增加 layout-aware `bindMaterial`；`SubmitPolicy` 在材质前绑定 mesh buffer | §3.3、§4.5、§10、adr/README |
| D21 | ADR-022：GPU-driven 剔除写入逐 item indirect 命令；索引/非索引共用 5-uint 槽位；无 compute 时回退 CPU | §2.6、§3.1、§4.5、§14、adr/README |
| D22 | ADR-023：`Texture` / `Buffer` 保持单所有者；`RefCountLifetimePolicy` 保留但暂不接入图形资源 | §3.3、§9、§14、adr/README |
| D23 | ADR-024：文字渲染采用 FreeType 运行时字形图集（位图 + SDF）；不采用 MSDF 离线管线 | §1.7 后说明、adr/README、TODO |
| D24 | ADR-025：`CommandBuffer` 核心录制接口保持纯虚；compute / indirect / query / secondary 通过可选能力接口暴露；删除静默空实现与默认 stride | §4.5、§10、adr/README |
| D25 | ADR-026：探测独立 transfer / compute 队列并回退 graphics；`submitAsync` + token 管理 staging / fence | §6.1、§9、adr/README |
| D26 | ADR-027：Descriptor indexing 与 runtime sampler array；能力门控，不支持时回退单 descriptor | §2.1、§3.3、§9、adr/README |
| D27 | ADR-028：ABI 稳定性策略——published ABI 范围、支持矩阵、语义化版本与弃用/破坏流程；pre-1.0 不承诺稳定 ABI | §0.5、adr/README、17 |
| D28 | ADR-029：多子通道 MSAA resolve——`SubpassDesc` 增加 `resolve_color` / `resolve_depth` / `depth_resolve_mode`；legacy 多子通道用 RenderPass2 支持每 subpass resolve | §7.1、adr/README、samples/subpass_demo |
| D29 | ADR-030：跨帧资源读取——`PassBuilder::readCrossFrame` 参与屏障但不建立帧内生产者依赖，支持 TAA history | §7.1、adr/README、samples/taa_demo |
| D30 | ADR-031：同步等待超时——`SyncPolicy::waitForFrame` 返回 `Expected`，有界超时，超时/设备丢失上报错误并跳过帧 | §9、adr/README、FrameDriver |

> D24–D26（ADR-025 ~ ADR-027）此前仅在 `adr/README.md` 登记，本轮按变更流程补录到本表；D27 为 ADR-028（2026-12-05）。
