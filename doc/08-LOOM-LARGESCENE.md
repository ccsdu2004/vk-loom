# 08. Loom LargeScene 样例文档（规划中 / 可编译子集）

> 本文档定义 `Profile::LargeScene()` 的验收样本：**10 万个可见实例、一个网格、一个材质、显式相机、GPU 驱动提交与剔除**。它同时覆盖 `07-LOOM-DATA-CONTRACTS.md` §11 中“不出现在 Hello World”的高级类型：`ExternalSemaphore`、`BorrowedResource` / `SharedResource`、`DeletionQueue` 直接使用、`Camera` 显式使用。
>
> **本文档只使用 `07` 与 `06` 已定义的 API。** 样例需要、但契约尚未定义的接口，统一登记在 §11“契约缺口”，不在样例中发明 API。§6 是当前可对着契约**编译**的 C++ 子集；§8 的部分内容在缺口关闭前是生命周期设计稿。

------

## 1. 验收目标

| 维度 | 目标 | 对应契约 |
| --- | --- | --- |
| 规模 | 100,000 个 `RenderItem`，扁平数组，无场景树 | 07 §3.1、§6.1 |
| 调度 | `GpuDriven` + `GpuCull` + `PerThread` + `Mailbox` | 06 §2.3、§2.6、§2.7、§2.8、§2.9 |
| 相机 | `Camera` + `Renderer::set_camera`，每帧更新 | 07 §4.2、§6.1 |
| 图 | 默认 forward pass；`export_dot` / `export_json` | 07 §7.2 |
| 所有权 | `OwnedResource` / `ResourceView` 主路径；`Borrowed` / `Shared` / `ExternalSemaphore` 高级路径 | 07 §5.2–§5.6 |
| 队列 | `DeletionQueue` 显式 `retire_value` | 07 §5.5 |
| 降级 | 无 compute → `GpuCull` / `GpuDriven` CPU fallback（警告）；无 mailbox → FIFO | 06 §2.0、§2.8、§2.9 |
| 可测 | 每项验收对应 TEST 或集成断言 | 07 §0.1、§10 |

**不验证**：

- 场景图 / ECS / 物理 / 动画系统（`02-LOOM-NON-GOALS.md` §1）；
- 绝对帧率数字（见 §7.3，数字必须由基准工具生成）；
- 多 pass 的材质分配：用 `submit_items(override_material)` 按 pass 覆盖材质（ADR-015，见 §11 G6）。

------

## 2. 前置条件

| 项 | 要求 |
| --- | --- |
| 图形 API | Vulkan 1.3+（动态渲染）或 `VK_KHR_dynamic_rendering` |
| 同步 | Vulkan 1.2+ timeline semaphore |
| 队列 | 至少一个支持 compute 的队列（`GpuDriven` / `GpuCull` 的硬性要求） |
| 呈现 | Mailbox 可选；不支持时回退 FIFO 并记录警告 |
| 编译器 | C++20（同 `04-LOOM-HELLOWORLD.md`） |
| 依赖 | Loom、glm、glslangValidator 或 shaderc |
| 数据规模 | 100k 实例 × 36 索引 = 3.6M 索引；目标 1600×900 |

**与 Simple 的差异**：`Simple` 在缺少 timeline / dynamic rendering 时由具体策略内部回退；它本身不使用 compute。`LargeScene` 优先使用 compute 路径；设备没有 compute 队列时 `GpuCull` / `GpuDriven` 回退到 CPU 路径并记录警告。`BackendPolicy::supportsComputePasses()` 为 false 的显式组合仍返回 `InvalidPolicyCombination`（06 §2.0、§2.9）。

------

## 3. 项目结构

```
large_scene/
├── CMakeLists.txt
├── src/
│   ├── main.cpp
│   ├── Scene.h              # 使用者代码：扁平数组生成
│   ├── scene.cpp
│   └── External.h           # 可选：外部资源/信号量适配
└── shaders/
    ├── mesh.vert
    └── mesh.frag
```

`scene.*` 是**使用者代码**，不是框架的一部分。框架不提供 `Scene` / `Entity` / `Node`（`02-LOOM-NON-GOALS.md` §1）。`CMakeLists.txt` 与 `04-LOOM-HELLOWORLD.md` §9 相同，只替换 shader 文件名。

------

## 4. 本样例使用的 API 引用表

| API | 定义位置 | 本文档用途 |
| --- | --- | --- |
| `loom::Profile::LargeScene()` / `Profile` 字段 | `include/loom/Profile.h`；07 §8；06 §2.9 | 预设组合 |
| `loom::Renderer::create(Window&, Profile)` | `include/loom/Renderer.h`；07 §6.1 | 创建渲染器 |
| `Renderer::set_camera(Camera*)` | 07 §6.1 | 注册相机 |
| `Renderer::submit(std::span<const RenderItem>)` | 07 §6.1 | 提交 100k items |
| `Renderer::begin_frame()` / `end_frame()` | 07 §6.1 | 帧驱动 |
| `Renderer::set_submit_policy` / `set_cull_policy` | 07 §6.1 | 帧边界切换策略 |
| `Renderer::graph()` | 07 §6.1 | 图导出 |
| `loom::Camera` | `include/loom/Camera.h`；07 §4.2 | 视图 / 投影 |
| `loom::RenderItem` / `BoundingBox` / `transformBounds` | `include/loom/RenderItem.h`；07 §3.1、§1.3 | 场景数据 |
| `loom::MeshHandle` / `MaterialHandle` / `MeshOwner` / `MaterialOwner` | 07 §3.2 | 资源引用与所有者 |
| `loom::MeshData` / `geometry::makeCube(...)` | 07 §1.4、§1.6 | 几何 |
| `loom::MaterialDesc` / `Material::setUniform` | 07 §2.1、§3.3 | 相机 UBO |
| `loom::FrameContext` | `include/loom/FrameContext.h`；07 §4.4 | 时间线、帧号、删除队列 |
| `loom::DeletionQueue` | 07 §5.5 | 显式延迟销毁 |
| `loom::BorrowedResource<T>` / `SharedResource<T>` / `ResourceView<T>` 转换 | 07 §5.3、§5.4 | 外部所有权与视图 |
| `loom::ExternalSemaphore` / `ExternalSyncPolicy` | `include/loom/ExternalSemaphore.h` + `include/loom/policy/SyncPolicy.h`；07 §5.6、06 §2.1 | 外部同步与注入 |
| `loom::RenderGraph::export_dot` / `export_json` | 07 §7.2 | 可调试性 |
| `loom::Error` / `Expected<T, Error>` | 07 §5.1 | 错误处理 |
| `loom::Profile::Expert()` | 07 §8；06 §2.9 | 自定义组合（可选） |

**注意**：`ExternalSemaphore` 定义在 `include/loom/ExternalSemaphore.h`，**不进入** `Loom.h` 聚合头。只有需要外部同步的高级使用者才显式 include `loom/ExternalSemaphore.h`（07 §5.6）。

------

## 5. 场景是扁平数组，不是场景图

Loom 的信念是“**场景是数据，渲染是工作图**”（`01-LOOM-PHILOSOPHY.md`）。10 万个物体不需要 `Scene` / `Entity`：一个 `std::vector<RenderItem>` 就是全部场景。使用者可以用树、ECS 或扁平数组组织数据，Loom 只消费最终的 `RenderItem` 列表。

### 5.1 实例数据

```
struct Instance {
    glm::mat4 transform;
};

std::vector<Instance> build_scene(uint32_t count) {
    std::vector<Instance> instances;
    instances.reserve(count);

    const uint32_t side = static_cast<uint32_t>(std::ceil(std::sqrt(float(count))));
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t x = i % side;
        const uint32_t y = i / side;
        const float fx = (float(x) - 0.5f * float(side)) * 1.5f;
        const float fy = (float(y) - 0.5f * float(side)) * 1.5f;
        const float fz = 0.5f * std::sin(0.05f * float(x)) * std::cos(0.05f * float(y));

        const glm::mat4 model =
            glm::translate(glm::mat4(1.0f), glm::vec3(fx, fy, fz)) *
            glm::rotate(glm::mat4(1.0f), 0.3f * float(i), glm::vec3(0.0f, 0.0f, 1.0f)) *
            glm::scale(glm::mat4(1.0f), glm::vec3(0.5f));

        instances.push_back({ .transform = model });
    }
    return instances;
}
```

### 5.2 从实例到 `RenderItem`

```
std::vector<loom::RenderItem> build_items(
    std::span<const Instance> instances,
    loom::MeshHandle mesh,
    loom::MaterialHandle material,
    const loom::BoundingBox& local_bounds)
{
    std::vector<loom::RenderItem> items;
    items.reserve(instances.size());

    for (uint32_t i = 0; i < instances.size(); ++i) {
        const glm::mat4& model = instances[i].transform;
        items.push_back(loom::RenderItem{
            .mesh            = mesh,
            .material        = material,
            .world_transform = model,
            .bounds          = loom::transformBounds(local_bounds, model),
            .layer_mask      = 0x1u,
            .sort_key        = 0,
            .custom_data     = i,
        });
    }
    return items;
}
```

**契约**：

- `bounds` 是**世界空间**包围盒。`transformBounds` 会变换 8 个角点后重新取 min/max，不是简单变换两个角点（07 §1.3）。
- `sort_key` / `custom_data` 框架不解释，供 `SubmitPolicy` 读取（07 §3.1）。本样例不依赖它们的语义。
- `layer_mask` 框架不解释。若要用它做分层过滤，必须同时提供自定义 `CullPolicy` / `SubmitPolicy`，不能假设默认策略认识某一位。
- `RenderItem` 是值语义；`mesh` / `material` 引用的资源必须比 items 活得更长（07 §3.1）。本样例中 `MeshOwner` / `MaterialOwner` 在 `main` 栈上持有到循环结束。
- 动画场景需要每帧重建 items。`reserve` 一次、复用 vector，避免每帧分配；重建成本是 O(n)，这是“扁平数组”的代价，也是它的可预测性。

------

## 6. 可编译子集：LargeScene + Camera + 100k submit

这一节只验收 **C++ 侧 API**：窗口、`Renderer`、`LargeScene`、`Camera`、材质、items、帧循环。逐实例 `model` 的约定已由 §11 G1 / `ADR-016` 关闭；下面的 shader 是该约定的参考实现，C++ 代码本身可对着契约编译。

### 6.1 主程序

```
#include <chrono>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <span>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <loom/Loom.h>
#include <loom/Window.h>
#include <loom/Renderer.h>
#include <loom/Camera.h>
#include <loom/MeshData.h>
#include <loom/Material.h>
#include <loom/RenderItem.h>
#include <loom_ext/geometry/Primitives.h>

struct CameraUniform {
    glm::mat4 view;
    glm::mat4 projection;
    glm::vec4 camera_position_time;
};

int main() {
    auto window_result = loom::Window::create({
        .title     = "Large Loom",
        .width     = 1600,
        .height    = 900,
        .resizable = true,
    });
    if (!window_result) {
        std::cerr << "Window::create failed: " << window_result.error().message << "\n";
        return 1;
    }
    auto window = std::move(*window_result);

    auto renderer_result = loom::Renderer::create(window, loom::Profile::LargeScene());
    if (!renderer_result) {
        std::cerr << "Renderer::create failed: " << renderer_result.error().message << "\n";
        return 1;
    }
    auto renderer = std::move(*renderer_result);

    auto mesh_result = renderer.create_mesh(std::move(
        *loom::geometry::makeCube(loom::geometry::CubeOptions{})));
    if (!mesh_result) {
        std::cerr << "create_mesh failed: " << mesh_result.error().message << "\n";
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    auto material_result = renderer.create_material({
        .vertex_shader   = "shaders/mesh.vert.spv",
        .fragment_shader = "shaders/mesh.frag.spv",
        .uniform_buffers = {
            { .binding = 0, .size = sizeof(CameraUniform) },  // 每帧相机数据
            { .binding = 1, .size = sizeof(glm::mat4) },      // 每 item 的 model，由 SubmitPolicy 写入
        },
        .requires_depth = true,
        .depth_test     = true,
        .depth_write    = true,
        .blend_mode     = loom::BlendMode::Opaque,
        .cull_mode      = loom::CullMode::Back,
    });
    if (!material_result) {
        std::cerr << "create_material failed: " << material_result.error().message << "\n";
        return 1;
    }
    auto material = std::move(*material_result);

    loom::Camera camera;
    camera.setPerspective(60.0f, 1600.0f / 900.0f, 0.1f, 500.0f);
    camera.lookAt({ 0.0f, 60.0f, 160.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f });
    renderer.set_camera(&camera);

    const auto instances = build_scene(100'000);
    const auto items = build_items(instances, mesh, material, mesh->localBounds());

    while (window.isOpen()) {
        window.pollEvents();

        auto frame = renderer.begin_frame();

        CameraUniform camera_uniform{
            .view                 = camera.view(),
            .projection           = camera.projection(),
            .camera_position_time = glm::vec4(camera.position(), frame.elapsedTime()),
        };
        auto uniform_result = material->setUniform(
            0, std::as_bytes(std::span<const CameraUniform>(&camera_uniform, 1)));
        if (!uniform_result) {
            std::cerr << "setUniform failed: " << uniform_result.error().message << "\n";
            return 1;
        }

        renderer.submit(items);
        renderer.end_frame();
    }
}
```

**逐行说明**：

| 代码 | 对应概念 | 框架内部行为 |
| --- | --- | --- |
| `Renderer::create(window, Profile::LargeScene())` | 门面 + 预设组合 | 校验组合；无 compute 队列时回退 CPU 并警告；装配 Timeline + Auto + GpuDriven + DynamicRendering + VMA + GpuCull + PerThread + Mailbox |
| `create_mesh(cube())` | 资源层 | 上传 24 顶点 + 36 索引；返回 `Expected<MeshOwner, Error>` |
| `create_material({...})` | 资源层 | 加载两个 SPIR-V；声明 binding 0/1；不解析 reflection（ADR-003） |
| `set_camera(&camera)` | 门面 + 相机 | 只保存指针；`begin_frame` 从相机读取矩阵填充 `FrameParams`，供 `CullPolicy` 使用 |
| `build_items(...)` | 使用者代码 | 纯数据；`transformBounds` 计算世界空间 AABB |
| `begin_frame()` | 帧驱动 | 等待帧同步、acquire、更新 `FrameContext`、注入 `currentRetireValue`、按需 `compile()` |
| `material->setUniform(0, ...)` | 材质运行时绑定 | 写入 binding 0；不重建管线（ADR-005） |
| `submit(items)` | 门面 | 只把 items 推入本帧列表，不立即 draw |
| `end_frame()` | 门面 + 图执行 | `CullPolicy` 过滤 → `GpuDrivenSubmitPolicy` 生成命令 → submit + present |

### 6.2 binding 1 的约定：逐实例 model 由 SubmitPolicy 写入

`MaterialDesc::uniform_buffers` 声明了两个 binding：

- **binding 0**：每帧相机 UBO。使用者每帧 `setUniform(0, ...)`。
- **binding 1**：每 item 的 `model` 矩阵（64 字节）。使用者**不调用** `setUniform(1, ...)`；`SubmitPolicy` 在每次绘制前把 `RenderItem::world_transform` 写入这个已声明的 binding。

为什么仍然声明 binding 1：ADR-003 要求 descriptor 绑定完全由 `MaterialDesc` 显式声明，框架不解析 SPIR-V。声明 binding 1 让 shader 的 `layout(binding = 1)` 与 `MaterialDesc` 对得上；值的来源是 `RenderItem`，不是 `Material::setUniform`。

该约定已写入 `06-LOOM-CHOICE-POINTS.md` §2.3 与 `07-LOOM-DATA-CONTRACTS.md` §3.1，并由 `ADR-016` 接受；它不新增公开类型。

### 6.3 Shader（参考实现）

`shaders/mesh.vert`：

```
#version 450

layout(binding = 0) uniform CameraUniform {
    mat4 view;
    mat4 projection;
    vec4 camera_position_time;
} camera;

layout(binding = 1) uniform PerObject {
    mat4 model;
} object;

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;

layout(location = 0) out vec3 out_normal;

void main() {
    vec4 world = object.model * vec4(in_position, 1.0);
    gl_Position = camera.projection * camera.view * world;
    out_normal = mat3(object.model) * in_normal;
}
```

`shaders/mesh.frag`：

```
#version 450

layout(location = 0) in vec3 in_normal;
layout(location = 0) out vec4 out_color;

void main() {
    vec3 n = normalize(in_normal);
    float lambert = max(dot(n, normalize(vec3(0.4, 0.8, 0.3))), 0.0);
    out_color = vec4(vec3(0.2 + 0.8 * lambert), 1.0);
}
```

编译：

```
glslangValidator -V shaders/mesh.vert -o shaders/mesh.vert.spv
glslangValidator -V shaders/mesh.frag -o shaders/mesh.frag.spv
```

**注意**：`requires_depth = true` 依赖“`LargeScene` 注入默认 forward pass，并读取 `requires_depth`”。该规则已由 `07-LOOM-DATA-CONTRACTS.md` §2.1 与 `06-LOOM-CHOICE-POINTS.md` §2.9 明确（Simple / Compatible / LargeScene 注入；Expert 不注入），因此 G2 已关闭，本样例不需要显式 `graph().clear()`。

------

## 7. 规模化与策略切换

### 7.1 基线：LargeScene + CpuSorted

要证明 `GpuDriven` 的收益，先要有一个只改 `submit` 的基线：

```
auto baseline = loom::Profile::LargeScene();
baseline.submit = loom::createCpuSortedSubmitPolicy();
auto renderer = loom::Renderer::create(window, std::move(baseline));
```

`LargeScene` 的其余 7 个策略不变，唯一差异是 CPU 排序提交。这样测到的差异才归因于 `SubmitPolicy`，不是同步、分配或呈现。

### 7.2 帧边界切换

```
auto switch_result = renderer.set_submit_policy(
    loom::createGpuDrivenSubmitPolicy());
if (!switch_result) {
    std::cerr << "set_submit_policy failed: " << switch_result.error().message << "\n";
    return 1;
}

auto cull_result = renderer.set_cull_policy(
    loom::createGpuCullPolicy());
if (!cull_result) {
    std::cerr << "set_cull_policy failed: " << cull_result.error().message << "\n";
    return 1;
}
```

**契约**：

- 必须在上一帧 `end_frame()` 之后、下一帧 `begin_frame()` 之前调用；帧中间调用返回 `PolicyChangeMidFrame`（07 §6.1）。
- 替换后重新校验兼容性矩阵；非法组合返回 `InvalidPolicyCombination`（06 §2.0）。
- `GpuCullPolicy` 需要 `BackendPolicy::supports_compute_passes()`；不满足时返回错误。设备已选后端支持 compute 但没有 compute 队列时，保留 CPU fallback 并警告。
- `GpuDrivenSubmitPolicy` + `NoneCullPolicy` 是允许但警告的组合（06 §2.0）。本样例用 `GpuCullPolicy`，不依赖警告路径。

### 7.3 性能对比的测量方法

**本文档不预填任何 FPS 或毫秒数字。** 数字必须由基准工具生成，并附机器配置；否则就是营销材料，不是验收。

测量设置：

| 项 | 值 |
| --- | --- |
| 场景 | 固定种子，100,000 个 cube，1600×900 |
| 帧数 | 300，丢弃前 60 帧 |
| 指标 | CPU 帧时间中位数 / p95；GPU 时间（timestamp query 或 RenderDoc） |
| 工具 | `std::chrono`（CPU）；`escape_hatch()` + timestamp query 或 RenderDoc（GPU）；`export_json()`（pass / 资源数量） |
| 对比组 | Simple + CpuSorted；LargeScene + CpuSorted；LargeScene + GpuDriven + GpuCull；LargeScene + GpuDriven + NoneCull |

验收标准：

1. 无验证层错误、无 `VK_ERROR_DEVICE_LOST`；
2. 100k 规模下，`GpuDriven` 的 CPU 提交时间低于 `CpuSorted`；
3. 总帧时间不劣于 `CpuSorted` 基线；
4. 同一场景两次运行的图像哈希在容差内一致（排除时间相关抖动）；
5. 结果可由 `tools/bench/large_scene` 重复生成，并记录 GPU / 驱动 / CPU 型号。

**如果第 2 条不成立**，说明 `GpuDriven` 的收益被其它开销吃掉（如每帧上传、描述符更新、同步等待）。这时应该用 `export_json()` 和 GPU 计时定位，而不是直接换更大规模的场景掩盖问题。

------

## 8. 高级所有权

`07-LOOM-DATA-CONTRACTS.md` §11 把以下类型列为“不出现在 Hello World”：`ExternalSemaphore`、`BorrowedResource` / `SharedResource`、`DeletionQueue` 直接使用。本节定义它们的验收方式；§8.1 / §8.2 均已可用，§8.2 的外部同步需要 `ManualLifetimePolicy` 组合。

### 8.1 `DeletionQueue` 直接使用

框架拥有的资源由 `OwnedResource` 析构自动入队（07 §5.2）。直接使用 `DeletionQueue` 的场景是：**外部创建、但由 Loom 的 GPU 时间线决定何时可以销毁**的原生对象。

```
auto frame = renderer.begin_frame();

auto& queue = frame.deletionQueue();
queue.push(frame.timelineValue(), [native = external_handle] {
    destroy_external(native);
});
```

**契约**：

- `push(retire_value, deleter)` 只在 `gpu_timeline_value >= retire_value` 时调用 `deleter`（07 §5.5）。
- `push(deleter)` 使用 `ResourceManager::currentRetireValue()`；显式传 `frame.timelineValue()` 更清楚，因为它表达“这个对象被当前帧使用，最早下一帧才能销毁”。
- 不要自己调用 `process()`；由 `LifetimePolicy` / 胶水层驱动。
- `push` 线程安全；`process` 同一时刻只能有一个线程调用。
- 对 `OwnedResource` 管理的资源，**不要**再手动 push 一次；析构已经入队，重复入队会双重销毁。

### 8.2 `BorrowedResource` / `SharedResource` / `ExternalSemaphore`

| 类型 | 语义 | 框架是否销毁 | 当前可用路径 | 缺口 |
| --- | --- | --- | --- | --- |
| `BorrowedResource<T>` | 外部拥有，框架借用 | 否；析构只调用 `on_release` | `BorrowedResource<T>(T*, on_release)` + `ResourceView<T>` 构造 | 无（G3 已关闭） |
| `SharedResource<T>` | 共享引用计数 | 最后一个 `shared_ptr` 销毁 | `SharedResource<T>(std::shared_ptr<T>)` + `get()` + `ResourceView<T>` 构造 | 无（G3 已关闭） |
| `ExternalSemaphore` | 外部同步对象 | 否 | `ExternalSemaphore::create(NativeSemaphoreHandle)` + `createExternalSyncPolicy(ExternalSemaphore&)` | 无（G4 已关闭） |

**生命周期契约**：

- `BorrowedResource` 的 `on_release` 是“框架不再使用”的通知，**不是释放**。框架绝不调用 Vulkan 销毁函数（07 §5.4）。
- `SharedResource` 的引用计数是线程安全的（`std::shared_ptr`）。
- `ExternalSemaphore` 由外部拥有；外部销毁前必须调用 `notifyDestroyed()`，之后框架不得再访问（07 §5.6）。
- 这三者都**不走** `LifetimePolicy`（06 §2.2）；它们的所有权语义与 `AutoLifetimePolicy` 的“框架拥有 + 时间线延迟销毁”不同。

**使用约束**：

- `ResourceView<T>` 从 `BorrowedResource` / `SharedResource` 构造时只取底层 `T*`，不拥有；包装必须比视图活得长，且不得从临时包装构造。
- 外部 `T` 的适配（例如从原生纹理句柄构造 `loom::Texture*`）由使用者/适配层负责；本契约只定义所有权包装与视图转换。
- `ExternalSyncPolicy` 只借用 `ExternalSemaphore`，不拥有；包装必须比策略活得长。外部同步与 `AutoLifetimePolicy` 不兼容，必须组合 `ManualLifetimePolicy`（06 §2.0）。
- `notifyDestroyed()` 之后，框架不得再访问信号量；`handle()` 返回空句柄。

### 8.3 四种所有权在场景中的位置

| 资源 | 所有权 | 谁保证生命周期 | 何时销毁 |
| --- | --- | --- | --- |
| `mesh` / `material` | `OwnedResource` + `ResourceView` | 使用者持有 owner 到提交完成 | owner 析构 → `DeletionQueue` → GPU 时间线越过 `retire_value` |
| 外部纹理 | `BorrowedResource` | 外部系统，`on_release` 之后 | 外部决定 |
| 共享纹理 | `SharedResource` | `shared_ptr` 引用计数 | 最后一个引用释放 |
| 外部信号量 | `ExternalSemaphore` | 外部，`notifyDestroyed()` 之前 | 外部决定 |
| 图内 texture / depth | `RenderGraph` | `RenderGraph` / `Renderer` | `clear()` 或 `Renderer` 销毁 |

------

## 9. 可调试性

### 9.1 图导出

```
auto frame = renderer.begin_frame();   // 首次 begin_frame 自动 compile

static bool exported = false;
if (!exported) {
    std::cout << renderer.graph().export_dot() << "\n";
    std::cout << renderer.graph().export_json() << "\n";
    exported = true;
}

renderer.submit(items);
renderer.end_frame();
```

**契约**：

- `export_dot` / `export_json` 在 `compile()` 之后、`execute()` 之前可调用（07 §7.2）。
- 输出包含 pass 依赖边、资源存活区间、插入的屏障。
- 不要每帧调用；它们会分配字符串，属于诊断路径。

### 9.2 帧统计

`FrameContext` 提供 `frameIndex()` / `timelineValue()` / `elapsedTime()` / `swapchainImageIndex()`（07 §4.4）。本样例用它们记录：

```
struct FrameStats {
    uint32_t frame_index;
    uint64_t timeline_value;
    float    elapsed_seconds;
};
```

GPU 计时不在公开契约中。需要 GPU 时间时，用 `CommandBuffer::escape_hatch()` 获取原生命令缓冲并插入 timestamp query；同步责任由使用者承担（07 §4.5、`05-LOOM-ARCHITECTURE.md` R5）。更简单的做法是用 RenderDoc 抓帧，读 pass 名称和 GPU 时间。

### 9.3 Debug marker

默认 forward pass 由框架自动打 `VkDebugUtilsLabel`（04 §10）。自定义 pass 通过 `CommandBuffer::debug_marker_begin` / `debug_marker_end` 成对调用；必须在同一次 `execute` 内配对（07 §4.5）。RenderDoc 抓帧时，10 万个 draw 会归组到 pass 名称下，而不是散落成匿名命令。

------

## 10. 验收清单

| 验收项 | 契约 | 验收方式 |
| --- | --- | --- |
| `Profile::LargeScene()` 在支持 compute 的设备上创建成功 | 06 §2.9 | 集成测试 |
| 显式无 compute 后端时 `Renderer::create` 返回 `InvalidPolicyCombination` | 06 §2.0、§2.9 | `renderer_contract`：显式非法组合 |
| `set_submit_policy` 帧中间调用返回 `PolicyChangeMidFrame` | 07 §6.1 | `renderer_contract`：`SetPolicyRejectedMidFrame` |
| 非法策略组合返回 `InvalidPolicyCombination` | 06 §2.0 | `renderer_contract`：`SetPolicyRejectedInvalidCombination` |
| `Camera` 修改在下一次 `begin_frame` 生效 | 07 §4.2、§6.1 | `renderer_contract`：`CameraInformsFrameParams` |
| `submit` 对无效 `bounds` 自动补全 | 07 §6.1 | `renderer_contract`：`SubmitFillsInvalidBounds` |
| 100k items 提交无验证层错误、无设备丢失 | 07 §6.1 | `integration/large_scene` |
| `GpuDriven` 在无 compute 后端被拒绝 | 06 §2.3、§2.0 | `submit_policy_contract`：`GpuDrivenRequiresCompute` |
| `GpuCull` 在无 compute 后端被拒绝 | 06 §2.6、§2.0 | `cull_policy_contract`：`GpuCullRequiresCompute` |
| Mailbox 不支持时回退 FIFO 并警告 | 06 §2.8 | `present_policy_contract`：`MailboxFallsBackToFifo` |
| `DeletionQueue::process` 只处理 `retire_value <= timeline` | 07 §5.5 | `resource_contract`：`ProcessRespectsTimeline` |
| `ExternalSemaphore::notifyDestroyed` 后不再访问 | 07 §5.6 | `resource_contract`：`NotifyDestroyedStopsAccess` |
| `export_dot` / `export_json` 包含 pass 与资源 | 07 §7.2 | `render_graph_contract`：`ExportContainsPassAndResources` |
| owner 活到提交完成，视图不悬空 | 07 §3.1、§5.3 | 集成测试 + ASan |
| 同场景两次运行图像哈希一致 | 08 §7.3 | `integration/large_scene` |

**契约测试与集成测试的分工**：契约测试验证类型和策略的可替换性；集成测试验证“100k items + 真实 Vulkan 设备”下的组合行为。两者都不能替代对方（07 §0.1）。

------

## 11. 契约缺口

本样例在实现前暴露了 6 个缺口；**G1 ~ G6 均已关闭**。**这不是文档的失败，是验收样本的职责**：如果样例需要某个接口、而契约里找不到定义，应在契约里补齐，而不是在样例里发明 API（04 开头的规则）。

| 编号 | 缺口 | 影响 | 建议 |
| --- | --- | --- | --- |
| **G1（已关闭）** | 逐实例 `model` 的 shader / `SubmitPolicy` 约定未写入契约 | — | ADR-016 Accepted：默认 binding 1，`SubmitPolicy` 写入 `world_transform`；已写入 06 §2.3 / 07 §3.1；契约测试 `SubmitPolicyWritesWorldTransform` |
| **G2（已关闭）** | `LargeScene` 是否注入默认 forward pass；`requires_depth` 是否适用 | — | 已由 07 §2.1 / 06 §2.9 明确：Simple / Compatible / LargeScene 注入，Expert 不注入 |
| **G3（已关闭）** | `BorrowedResource` / `SharedResource` 无法转成 `ResourceView<T>`，也没有 `Renderer` 注册入口 | — | ADR-012 Accepted：`ResourceView<T>` 可从两种包装构造；视图不拥有底层对象；无需 `Renderer` 注册 |
| **G4（已关闭）** | `ExternalSemaphore` 无构造 / 注入 `ExternalSyncPolicy` 的路径 | — | ADR-013 Accepted：`ExternalSemaphore::create` + `createExternalSyncPolicy(ExternalSemaphore&)`；需 `ManualLifetimePolicy` |
| **G5（已关闭）** | 自定义图没有 swapchain 输出声明 | — | ADR-014 Accepted：`PassBuilder::write_swapchain()`；每图恰好一个输出，零/多输出 `compile()` 失败 |
| **G6（已关闭）** | `submit_items()` 不支持按 pass 过滤材质 | — | ADR-015 Accepted：`submit_items(override_material)` + `SubmitContext::override_material`；items 集合不变 |

**关闭后的多 pass 写法**（示意，完整契约见 `07` §7.1 / §7.2）：

```cpp
loom::TextureHandle  shadow_map;
loom::MaterialHandle shadow_material;   // depth-only 材质（ADR-001：显式 shader）
loom::Camera         light_camera;      // 光源视角

renderer.graph().add_pass("shadow", [&](loom::PassBuilder& p) {
    shadow_map = p.create_depth("shadow_map", { .format = loom::DepthFormat::D32 });
    p.write(shadow_map);
    p.set_camera(light_camera);
    p.submit_items(shadow_material);   // ADR-015：整批换成 depth-only 材质
});

renderer.graph().add_pass("forward", [&](loom::PassBuilder& p) {
    p.read(shadow_map);
    auto depth = p.create_depth("depth", { .format = loom::DepthFormat::D32 });
    p.write(depth);
    p.write_swapchain();               // ADR-014：声明最后写屏
    p.submit_items();                  // 使用 item.material
});
```

**阻塞关系**：

- G1 ~ G6 均已关闭；多 pass 后续样本的契约已就绪。

G1 ~ G6 已关闭；在实现落地前，`08` 的状态是 **“API 验收设计 + 可编译子集”**，不是“已跑通样本”。这与 `05-LOOM-ARCHITECTURE.md` §6 的冻结门槛一致：冻结前必须把“待拍板”条目清零。

------

## 12. 与 Hello World 的关系

| 维度 | `04-LOOM-HELLOWORLD.md` | 本文档 |
| --- | --- | --- |
| 入口 | `App` / `Renderer` | `Renderer` |
| Profile | `Simple` | `LargeScene` |
| 规模 | 1 个三角形 | 100,000 个 cube |
| 相机 | 默认透视相机 | 显式 `Camera` |
| 提交 | `CpuSorted` | `GpuDriven` |
| 剔除 | `Frustum` | `GpuCull` |
| 所有权 | `OwnedResource` / `ResourceView` | 增加 `Borrowed` / `Shared` / `ExternalSemaphore` |
| 图 | 默认 forward pass | 默认 forward pass + `export_dot` / `export_json` |
| 验收 | 契约编译 | 契约编译 + 100k 集成 + 性能方法 |

**04 验证“好用”，08 验证“能扛规模，且所有权说得清”。** 两者都不是功能演示：04 的每一行对应契约的一个声明，08 的每一项对应一个可测的规模 / 所有权断言。

后续验收样本（不属于 08）：

1. **带纹理的立方体**：验证 `MaterialDesc::image_views`、`Material::setTexture`、descriptor 系统激活；
2. **shadow + forward 双 pass**：G5 / G6 已由 ADR-014 / ADR-015 关闭，可直接作为下一个样本；
3. **自定义 `SyncPolicy`**：验证策略替换与契约测试；
4. **基准工具 `tools/bench/large_scene`**：把 §7.3 的方法固化成可重复命令。

**08 的完成条件**：G1 ~ G4 已关闭；100k 集成测试通过、无验证层错误、基准可重复。G5 / G6 也已关闭，但属于多 pass 后续样本，不阻塞 08。缺一项都不算完成——这是 `02-LOOM-NON-GOALS.md` §9 的镜像：没有调试导出、文档与示例的核心特性，不算完成。
