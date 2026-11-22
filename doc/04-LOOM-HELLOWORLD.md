# 04. Loom Hello World 样例文档

> 本文档演示如何用 Loom 渲染一个三角形。它同时是**框架的验收样本**：如果样例中的每一行代码都能在框架里找到对应声明、且写起来自然，说明接口设计成立；如果某一行写起来别扭，说明接口有问题，应回头修改。
>
> **本文档只使用 `07-LOOM-DATA-CONTRACTS.md` 和接口头文件中已定义的 API。** 若样例中出现的 API 在数据契约里找不到定义，那是数据契约的缺陷，应在数据契约里补齐，而非在样例文档中发明新 API。

------

## 1. 前置条件

| 项       | 要求                                                         |
| -------- | ------------------------------------------------------------ |
| 平台     | Windows / Linux / macOS                                      |
| 编译器   | 支持 C++20 的编译器（GCC 11+ / Clang 13+ / MSVC 19.30+）     |
| 图形 API | Vulkan 1.2+（`VK_KHR_timeline_semaphore` 或 1.2 核心）；动态渲染需 Vulkan 1.3+ 或 `VK_KHR_dynamic_rendering` |
| 依赖     | Loom 框架、GLFW（框架内部集成）、glm、glslangValidator 或 shaderc |

**平台回退**：若设备不支持动态渲染，`Profile::Simple` 自动回退到传统 RenderPass 后端；若设备不支持 Timeline Semaphore，自动回退到 Fence 数组同步。**使用者代码不需要修改。** 两条回退路径均已在 `06-LOOM-CHOICE-POINTS.md` 登记。

------

## 2. 项目结构

```
hello_loom/
├── CMakeLists.txt
├── src/
│   └── main.cpp
└── shaders/
    ├── triangle.vert
    └── triangle.frag
```



------

## 3. 本样例使用的 API 引用表

下表列出样例中出现的每个 API，以及它在 `07-LOOM-DATA-CONTRACTS.md` 或策略头文件中的定义位置。**这是本文档的前置条件——没有这张表，样例就是悬空的。**

| API | 定义位置 |
| --- | --- |
| `loom::App::create` / `create_mesh` / `create_material` / `draw` / `run` | `include/loom/App.h`；契约 §6.2 |
| `loom::Window::create(WindowDesc)` / `isOpen` / `pollEvents` | `include/loom/Window.h`；契约 §4.1 |
| `loom::Renderer::create(Window&, Profile) -> Expected<Renderer, Error>` | `include/loom/Renderer.h`；契约 §6.1 |
| `loom::Renderer::create_mesh(MeshData) -> Expected<MeshOwner, Error>` | `include/loom/Renderer.h`；契约 §6.1 |
| `loom::Renderer::create_material(MaterialDesc) -> Expected<MaterialOwner, Error>` | `include/loom/Renderer.h`；契约 §6.1 |
| `loom::Renderer::draw(MeshHandle, MaterialHandle)` | `include/loom/Renderer.h`；契约 §6.1 |
| `loom::Renderer::draw(MeshHandle, MaterialHandle, const glm::mat4&)` | 同上 |
| `loom::Renderer::submit(std::span<const RenderItem>)` | 同上 |
| `loom::Renderer::begin_frame() -> FrameContext` | 同上 |
| `loom::Renderer::end_frame()` | 同上 |
| `loom::Renderer::set_submit_policy(std::unique_ptr<SubmitPolicy>) -> Expected<void, Error>` | 同上 |
| `loom::Renderer::graph() -> RenderGraph&` | 同上 |
| `loom::RenderGraph::clear()` / `add_pass` / `compile` / `execute` / `export_dot` | `include/loom/RenderGraph.h`；契约 §7.2 |
| `loom::MaterialDesc`（`vertex_shader` / `fragment_shader` / `uniform_buffers` / `image_views` / `requires_depth` / `depth_test` / `depth_write` / `blend_mode` / `cull_mode`） | `include/loom/Material.h`；契约 §2.1 |
| `loom::MeshData` / `loom::VertexLayout` / `loom::mesh_data::fromPositions` / `fromInterleaved` | `include/loom/MeshData.h`；契约 §1 |
| `loom::geometry::makeTriangle()` / `makeCube()` | `include/loom_ext/geometry/Primitives.h`；契约 §1.6 |
| `loom::FrameContext::elapsedTime()` / `timelineValue()` / `swapchainImageIndex()` | `include/loom/FrameContext.h`；契约 §4.4 |
| `loom::Profile::Simple()` / `PresentPolicy` / `SubmitPolicy` | `include/loom/Profile.h` + `include/loom/policy/*.h`；契约 §8、`06-LOOM-CHOICE-POINTS.md` |

------

## 4. Shader（用户提供）

决策（ADR-001）：**框架不内置 shader**。用户必须提供自己的 vertex 和 fragment shader。

### `shaders/triangle.vert`

```
#version 450

layout(location = 0) in vec3 in_position;

void main() {
    gl_Position = vec4(in_position, 1.0);
}
```



### `shaders/triangle.frag`

```
#version 450

layout(location = 0) out vec4 out_color;

void main() {
    out_color = vec4(1.0, 0.5, 0.2, 1.0);
}
```



### 编译 shader

```
glslangValidator -V shaders/triangle.vert -o shaders/triangle.vert.spv
glslangValidator -V shaders/triangle.frag -o shaders/triangle.frag.spv
```



------

## 5. 三层样例：从最简到完全显式

同一个三角形，给三种写法。**它们是同一个框架的不同入口，不是三个不同的程序。**

### 5.1 最简版：`App` 封装（核心 6 行，含 include 共 12 行）

```
#include <loom/Loom.h>
#include <loom/MeshData.h>
#include <loom_ext/geometry/Primitives.h>

int main() {
    auto app = loom::App::create("Hello Loom");
    auto mesh = app.create_mesh(std::move(*loom::geometry::makeTriangle(loom::geometry::TriangleOptions{})));
    auto material = app.create_material({
        .vertex_shader   = "shaders/triangle.vert.spv",
        .fragment_shader = "shaders/triangle.frag.spv",
    });
    app.run([&] { app.draw(mesh, material); });
}
```



**这一层验证"好用"**：6 行核心代码完成窗口、设备、交换链、渲染管线、同步、渲染循环的全部工作。`App` 内部使用 `Profile::Simple`，自动处理 descriptor 跳过、动态 viewport、默认 forward pass。

### 5.2 标准版：显式 `Renderer`（核心约 20 行，含错误处理约 35 行）

```
#include <iostream>
#include <utility>
#include <loom/Loom.h>
#include <loom/Window.h>
#include <loom/Renderer.h>
#include <loom/MeshData.h>
#include <loom_ext/geometry/Primitives.h>

int main() {
    auto window_result = loom::Window::create({
        .title = "Hello Loom",
        .width = 1280,
        .height = 720,
    });
    if (!window_result) {
        std::cerr << "Window::create failed: " << window_result.error().message << "\n";
        return 1;
    }
    auto window = std::move(*window_result);

    auto renderer_result = loom::Renderer::create(window, loom::Profile::Simple());
    if (!renderer_result) {
        std::cerr << "Renderer::create failed: " << renderer_result.error().message << "\n";
        return 1;
    }
    auto renderer = std::move(*renderer_result);

    auto mesh_result = renderer.create_mesh(std::move(*loom::geometry::makeTriangle(loom::geometry::TriangleOptions{})));
    if (!mesh_result) {
        std::cerr << "create_mesh failed: " << mesh_result.error().message << "\n";
        return 1;
    }
    auto mesh = std::move(*mesh_result);

    auto material_result = renderer.create_material({
        .vertex_shader   = "shaders/triangle.vert.spv",
        .fragment_shader = "shaders/triangle.frag.spv",
    });
    if (!material_result) {
        std::cerr << "create_material failed: " << material_result.error().message << "\n";
        return 1;
    }
    auto material = std::move(*material_result);

    while (window.isOpen()) {
        window.pollEvents();

        auto frame = renderer.begin_frame();
        (void)frame;                        // 需要 elapsed_time / timeline_value 时使用
        renderer.draw(mesh, material);      // 语法糖，内部构造 RenderItem{mesh, material, identity, ...}
        renderer.end_frame();
    }
}
```



**这一层是核心 API**。`App` 只是它的便捷封装。`draw` 接受 `MeshHandle` / `MaterialHandle`（轻量引用）；`MeshOwner` / `MaterialOwner` 通过隐式转换变成视图，所有者由使用者在 loop 外持有。

**这一层为什么长于 20 行**：`Renderer` 的所有创建接口都返回 `Expected`，错误处理是产品代码的一部分。原型阶段可以省略检查，但**不要省略 `std::move(*result)`**——`Expected` 没有到 `T` 的隐式转换。

### 5.3 自定义顶点数据版

不使用 `geometry::makeTriangle`，自己提供顶点数据：

```
#include <array>
#include <iostream>
#include <utility>
#include <loom/Loom.h>
#include <loom/Window.h>
#include <loom/Renderer.h>
#include <loom/MeshData.h>

int main() {
    auto window_result = loom::Window::create({
        .title = "Hello Loom",
        .width = 1280,
        .height = 720,
    });
    if (!window_result) { std::cerr << window_result.error().message << "\n"; return 1; }
    auto window = std::move(*window_result);

    auto renderer_result = loom::Renderer::create(window, loom::Profile::Simple());
    if (!renderer_result) { std::cerr << renderer_result.error().message << "\n"; return 1; }
    auto renderer = std::move(*renderer_result);

    // std::span 不能从 initializer_list 构造，必须先有连续存储
    const std::array<glm::vec3, 3> positions = {{
        { 0.0f, -0.5f, 0.0f },
        { 0.5f,  0.5f, 0.0f },
        {-0.5f,  0.5f, 0.0f },
    }};

    // 值语义 MeshData：原始字节 + 布局描述
    auto mesh_result = renderer.create_mesh(loom::mesh_data::fromPositions(positions));
    if (!mesh_result) { std::cerr << mesh_result.error().message << "\n"; return 1; }
    auto mesh = std::move(*mesh_result);

    auto material_result = renderer.create_material({
        .vertex_shader   = "shaders/triangle.vert.spv",
        .fragment_shader = "shaders/triangle.frag.spv",
    });
    if (!material_result) { std::cerr << material_result.error().message << "\n"; return 1; }
    auto material = std::move(*material_result);

    while (window.isOpen()) {
        window.pollEvents();
        auto frame = renderer.begin_frame();
        (void)frame;
        renderer.draw(mesh, material);
        renderer.end_frame();
    }
}
```



**这一层展示 `MeshData` 的形态**：`fromPositions` 内部构造 `VertexLayout{ stride=12, attributes=[{location=0, format=FLOAT3, offset=0}], input_rate=PerVertex }`，`vertex_data` 是 36 字节连续内存，可直接 `memcpy` 上传。

------

## 6. 核心类型：以契约为准

> 本节**不再定义任何类型**。样例用到的每个公开类型都只在 `07-LOOM-DATA-CONTRACTS.md` 中定义；这里只给出索引，避免同一 API 在两处漂移（R8）。

| 样例中的类型 / API | 契约位置 |
| --- | --- |
| `MaterialDesc`、`BlendMode`、`CullMode` | `07-LOOM-DATA-CONTRACTS.md` §2.1 |
| `Renderer::create` / `create_mesh` / `create_material` / `draw` / `submit` / `graph` | §6.1 |
| `App` | §6.2 |
| `PassBuilder`、`RenderGraph::clear` / `add_pass` / `compile` / `execute`、`write_swapchain` / `submit_items` | §7.1、§7.2 |
| `SubmitContext`（策略的 items 输入） | §7.0 |
| `Expected` / `Error` | §5.1 |

**关键设计（ADR-003）**：框架**不解析 SPIR-V 的反射信息**，descriptor 绑定完全依赖 `MaterialDesc` 的显式声明。理由：reflection 在 push constant、storage buffer、bindless 等复杂场景下不可靠，且会引入对 SPIRV-Reflect 或 glslang 运行时库的依赖。



------

## 7. 每一行的解释

以 5.2 标准版为例。

| 代码                                                | 对应概念                                   | 框架内部行为                                                 |
| --------------------------------------------------- | ------------------------------------------ | ------------------------------------------------------------ |
| `loom::Window::create({...})`                       | 平台层 `Window`                            | 创建 GLFW 窗口，注册 resize/close 回调。**不碰 Vulkan，也不向 `Renderer` 通知 resize**；只更新 `width()` / `height()` [ADR-009] |
| `loom::Renderer::create(window, profile)`           | 门面层 `Renderer`                          | 依次创建 `Device`（Instance / Surface / 物理逻辑设备 / 队列）、`SwapChain`、按 `Profile::Simple` 装配策略（Timeline + Auto + CpuSorted + DynamicRendering + VMA + Frustum + PerFrame + VSync），注入默认 `forward` pass；非法组合返回 `Expected` 错误 |
| `renderer.create_mesh(*geometry::makeTriangle(...))` | 资源层 `MeshData` → `MeshOwner`            | 接收值语义 `MeshData`；创建 staging buffer 上传顶点；创建 device-local vertex buffer；返回 `Expected<OwnedResource<Mesh>, Error>`。**用户不调用任何 `vkCreateBuffer`。** |
| `renderer.create_material({...})`                   | 资源层 `MaterialDesc` → `MaterialOwner`    | 加载两个 SPIR-V 文件创建 `VkShaderModule`；**不解析 reflection**（ADR-003），descriptor 绑定完全依赖 `MaterialDesc` 的显式声明；无 binding 声明时跳过 descriptor 系统；`requires_depth` 只影响默认 forward pass [ADR-006]；创建 `VkPipelineLayout`（空）和 `VkPipeline`（动态 viewport/scissor） |
| `window.isOpen()` / `pollEvents()`                | 平台层 `Window`                            | 返回 `!glfwWindowShouldClose`；调用 `glfwPollEvents`；resize 后仅更新尺寸，`Renderer::begin_frame` 在下一帧主动检测并重建 swapchain |
| `renderer.begin_frame()`                            | 门面层 `Renderer` + `FrameContext`         | 等待当前帧的 `FrameSync`；`vkAcquireNextImageKHR`；更新 `FrameContext`（时间线值、image index、帧号、命令缓冲、elapsed time）；把时间线值注入 `ResourceManager::currentRetireValue()` 并执行 `LifetimePolicy::collectGarbage()` |
| `renderer.draw(mesh, material)`                     | 门面层 `Renderer` 便捷 API                 | 构造 `RenderItem{ mesh, material, world_transform=identity, bounds=mesh.local_bounds, sort_key=0 }`，推入本帧 item 列表。**不立即发 draw。** |
| `renderer.end_frame()`                              | 门面层 `Renderer` + `RenderGraph::execute` | 经 `CullPolicy` 过滤后调用 `RenderGraph::execute(cb, params, items)`；默认 forward pass 内 `SubmitPolicy::CpuSorted` **生成**按 `pipeline` 排序的绘制命令（`vkCmdBindVertexBuffers` + `vkCmdDraw`）；`vkQueueSubmit` + `vkQueuePresentKHR` |

**这一行表格是本样例最重要的部分**：它证明用户写的每一行都能追溯到框架的某个具体职责，没有"魔法"。

------

## 8. 关键设计在样例中的体现

### 🎯 决策 1（ADR-001）：显式 shader

`MaterialDesc` 里 `vertex_shader` 和 `fragment_shader` 是**必填字段**。未填则编译期报错。**没有 `loom::materials::solid_color()`。**

### 🎯 决策 2：跳过 descriptor / depth

这个三角形没有 uniform buffer、没有 texture、没有深度需求 → 框架**不创建 descriptor set，不创建 depth attachment**。若之后想加 uniform buffer，补上 `MaterialDesc::uniform_buffers` 字段即可，框架检测到非空才激活 descriptor 系统。

### 🎯 决策 3：动态 viewport

窗口 resize 时，框架通过 `vkCmdSetViewport` / `vkCmdSetScissor` 设置新尺寸。**`VkPipeline` 不重建**。设备不支持动态 viewport 时回退到静态 viewport + resize 重建管线，**用户代码不变**。

### 🎯 决策 4（ADR-002）：`MeshData` 值语义

```
MeshData{
    .vertex_data  = std::vector<std::byte>{ /* 36 字节，3 × vec3 */ },
    .indices      = {},
    .layout       = VertexLayout{
        .stride     = 12,
        .attributes = {{ location=0, format=FLOAT3, offset=0 }},
        .input_rate = PerVertex,
    },
    .local_bounds = BoundingBox{ .min={-0.5f,-0.5f,0}, .max={0.5f,0.5f,0} },
}
```



**`vertex_data` 是连续字节，`create_mesh` 直接 `memcpy` 上传**，不逐元素序列化。**没有 `VertexBase\*`、没有虚函数、没有指针追逐。**

### 🎯 决策 5：`geometry`


```
namespace loom::geometry {
    struct TriangleOptions { bool with_normals = true; bool with_texcoords = true; };
    struct CubeOptions { float size = 1.0f; bool with_normals = true; bool with_texcoords = true; };

    Expected<MeshData, GeometryError> makeTriangle(const TriangleOptions&);
    Expected<MeshData, GeometryError> makeCube(const CubeOptions&);
    Expected<MeshData, GeometryError> makePrimitive(const PrimitiveSpec&);
}
```

`makeTriangle` / `makeCube` 返回 `Expected<MeshData, GeometryError>`，调用方必须处理错误后再把 `MeshData` 交给 `create_mesh`。内置函数只是减少手写顶点的样板。**返回 `MeshData`，不返回 GPU 资源。**

------

## 9. CMakeLists.txt

```
cmake_minimum_required(VERSION 3.20)
project(hello_loom LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Vulkan REQUIRED)

# glm 由 Loom 的 third_party 提供，loom::loom 会传递 include 路径；
# 若使用独立安装的 glm，保持与 Loom vendored 版本兼容。

add_subdirectory(loom)   # 或 find_package(loom REQUIRED)

add_executable(hello_loom src/main.cpp)

target_link_libraries(hello_loom PRIVATE
    loom::loom
    Vulkan::Vulkan
)

# shader 编译到 build 目录
add_custom_command(
    OUTPUT  ${CMAKE_CURRENT_BINARY_DIR}/shaders/triangle.vert.spv
            ${CMAKE_CURRENT_BINARY_DIR}/shaders/triangle.frag.spv
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/shaders
    COMMAND glslangValidator -V ${CMAKE_CURRENT_SOURCE_DIR}/shaders/triangle.vert
            -o ${CMAKE_CURRENT_BINARY_DIR}/shaders/triangle.vert.spv
    COMMAND glslangValidator -V ${CMAKE_CURRENT_SOURCE_DIR}/shaders/triangle.frag
            -o ${CMAKE_CURRENT_BINARY_DIR}/shaders/triangle.frag.spv
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/shaders/triangle.vert
            ${CMAKE_CURRENT_SOURCE_DIR}/shaders/triangle.frag
)
add_custom_target(compile_shaders ALL
    DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/shaders/triangle.vert.spv
            ${CMAKE_CURRENT_BINARY_DIR}/shaders/triangle.frag.spv
)
add_dependencies(hello_loom compile_shaders)
```



### 运行

shader 编译到 build 目录的 `shaders/` 下。运行时必须以 **build 目录**为工作目录：

```
cd build && ./hello_loom
```



或者用 CMake 的 `configure_file` / `file(COPY ...)` 把 shader 拷贝到可执行文件旁边，代码里用相对可执行文件的路径。

------

## 10. 这个样例验证了什么

| 哲学信念                             | 样例中的体现                                                 |
| ------------------------------------ | ------------------------------------------------------------ |
| **场景是数据，渲染是工作图**         | 无场景树；`mesh` / `material` 是资源，`draw` 提交的是 `RenderItem`（纯数据）；渲染由默认 forward pass 完成 |
| **给选择，不给决定**                 | 三层样例：`App` 封装、`Renderer` 显式、自定义 `MeshData`；使用者按需选层 |
| **默认值必须有主见，逃生舱必须存在** | `Profile::Simple` 有主见；换 `PresentPolicy` 只改 `Profile` 一行；换整个 Profile 用 `Profile::Expert()`；`set_submit_policy` 支持运行中替换 |
| **契约先于实现**                     | 样例每一行对应数据契约的一个声明；没有"隐藏 API"（见 §3 引用表） |
| **可调试性是架构的一部分**           | `renderer.graph().export_dot()` 可导出图；每个 pass 自动打 `VkDebugUtilsLabel`，RenderDoc 抓帧时直接看到 `forward` |

------

## 11. 常见问题

### Q1：为什么不内置 `solid_color` 材质？

见 ADR-001。内置 shader 容易被误用为生产材质，且给框架引入隐式的二进制依赖。框架内置的是 mesh 和 pass 配置，不是 shader。

### Q2：为什么三角形不需要 descriptor set？

因为 `MaterialDesc` 没有声明 `uniform_buffers`、没有声明 `image_views`。descriptor 系统是**按需激活**的。用户第一次声明 binding 时，框架才创建 `VkDescriptorSetLayout` / `VkDescriptorPool` / `VkDescriptorSet`。

### Q3：窗口 resize 时会发生什么？

`Window` 的 resize 回调**只更新自身尺寸**，不通知 `Renderer` [ADR-009]。下一帧 `begin_frame` 检测到尺寸变化后：

1. 等待**正在使用旧 swapchain image 的帧**完成（具体等待哪些帧由 `SyncPolicy` 决定，`Profile::Simple` 的 Timeline 策略等待当前 image 对应的帧）；
2. 重建 `SwapChain`；
3. **不重建管线**（viewport/scissor 是动态状态）；
4. 重建 forward pass 的 attachment（color/depth，若已激活）；
5. 继续渲染。

用户代码不需要处理 resize。

### Q4：如果我要画 1000 个三角形怎么办？

```
while (window.isOpen()) {
    window.pollEvents();
    auto frame = renderer.begin_frame();

    float t = frame.elapsedTime();
    for (int i = 0; i < 1000; ++i) {
        renderer.draw(mesh, material, compute_transform(i, t));
    }

    renderer.end_frame();
}
```



`renderer.draw` 是便捷 API，内部构造 `RenderItem` 推入列表。`CpuSortedSubmitPolicy` 按 `pipeline` 排序，减少状态切换。

当物体数量增长到 CPU 排序成为瓶颈时，在帧边界切换提交策略：

```
auto change = renderer.set_submit_policy(loom::createGpuDrivenSubmitPolicy());
if (!change) {
    std::cerr << "set_submit_policy failed: " << change.error().message << "\n";
}
```

**注意**：`set_submit_policy` 必须在 `begin_frame` 之前、上一帧已结束时调用，且返回 `Expected<void, Error>`。框架会重新校验兼容性矩阵——`GpuDriven` 需要 `BackendPolicy::supports_compute_passes()`，若当前后端不支持会返回 `InvalidPolicyCombination`；帧中间调用返回 `PolicyChangeMidFrame`。

### Q5：如果我要用自己的顶点格式怎么办？

```
struct MyVertex {
    float position[3];   // 用 float[3] 而非 glm::vec3，避免 GLM 对齐问题
    float normal[3];
    float uv[2];
};

auto mesh_result = renderer.create_mesh(loom::mesh_data::fromInterleaved<MyVertex>(
    my_vertices,
    loom::VertexLayout{
        .stride = sizeof(MyVertex),
        .attributes = {
            { .location=0, .format=loom::VertexFormat::FLOAT3, .offset=offsetof(MyVertex, position) },
            { .location=1, .format=loom::VertexFormat::FLOAT3, .offset=offsetof(MyVertex, normal)   },
            { .location=2, .format=loom::VertexFormat::FLOAT2, .offset=offsetof(MyVertex, uv)       },
        },
        .input_rate = loom::VertexInputRate::PerVertex,
    }
));
if (!mesh_result) { std::cerr << mesh_result.error().message << "\n"; return 1; }
auto mesh = std::move(*mesh_result);
```



**注意 GLM 对齐**：若使用 `glm::vec3` 且定义了 `GLM_FORCE_ALIGNED_GENTYPES`，`sizeof(MyVertex)` 会因 16 字节对齐而变大，`offsetof` 也不再是预期值。上述样例用 `float[3]` 规避。若坚持用 `glm::vec3`，需定义 `GLM_FORCE_PACKED`。

**`fromInterleaved` 的契约**：当 `sizeof(MyVertex) == layout.stride` 时，内部是一次 `memcpy`；否则逐元素按 `stride` 拷贝并零填充。**没有继承、没有虚函数、没有对象树。**

### Q6：如果我要自定义渲染管线（比如加一个 shadow pass）怎么办？

```
renderer.graph().clear();   // 清空 Profile::Simple 注入的默认 forward pass

// 句柄有效到下一次 clear()；add_pass 的 lambda 在定义期按声明顺序执行
loom::TextureHandle  shadow_map;
loom::MaterialHandle shadow_material;   // 使用者创建的 depth-only 材质（ADR-001）

renderer.graph().add_pass("shadow", [&](loom::PassBuilder& p) {
    shadow_map = p.create_depth("shadow_map", { .format = loom::DepthFormat::D32 });
    p.write(shadow_map);
    p.submit_items(shadow_material);   // ADR-015：整批换成 depth-only 材质
});

renderer.graph().add_pass("forward", [&](loom::PassBuilder& p) {
    p.read(shadow_map);
    auto depth = p.create_depth("depth", { .format = loom::DepthFormat::D32 });
    p.write(depth);
    p.write_swapchain();               // ADR-014：声明最后写屏
    p.submit_items();                  // 使用各自 item.material
});
```

`shadow_material` 是使用者创建的 depth-only 材质；ADR-001 要求材质显式提供 shader，框架不内置默认材质。`write_swapchain()` 不返回句柄，swapchain 图像不能被当作普通纹理读写；需要后处理时先渲染到 `create_texture` 的中间纹理，再由最终 pass 读取并写屏。

默认 forward pass 是 `Profile::Simple` 注入的，`clear()` 后可以完全自定义。这是"默认值有主见，但可覆盖"的体现。

**两个容易踩的坑**：

- `PassBuilder::read/write` 接受 `ResourceHandle`，**没有按名字查找的重载**；跨 pass 引用要在 `add_pass` 之前声明句柄变量，由先执行的 lambda 赋值。
- `add_pass` 的 lambda **只在定义期执行一次**，不是每帧执行；每帧变化的参数必须走 `set_callback` 的 `FrameParams`，不能靠闭包捕获。

### Q7：shader 文件找不到 / 创建资源失败怎么办？

框架在所有资源创建接口上返回 `Expected<T, Error>`（类型定义在 `07-LOOM-DATA-CONTRACTS.md` 的"错误处理"章节）：

```
auto mesh_result = renderer.create_mesh(std::move(*loom::geometry::makeTriangle(loom::geometry::TriangleOptions{})));
if (!mesh_result) {
    std::cerr << "create_mesh failed: " << mesh_result.error().message << "\n";
    return 1;
}
auto mesh = std::move(*mesh_result);   // Owner 是 move-only
```



- `Renderer` 显式 API 返回 `Expected<T>`，使用者显式处理，适合产品代码；
- `App` 的 `create*` **不返回 `Expected`**：失败时打印错误并退出，适合原型；这是契约 §5.1 的显式例外；
- 两种入口行为一致：**创建失败时不崩溃，给出可定位的错误信息**；区别只在于 `Renderer` 把错误交给你，`App` 替你终止。

------

## 12. 下一步

这个样例跑通后，下一个验收样本应该是：

1. **带纹理的立方体**：验证 descriptor 系统激活、`MaterialDesc::image_views` 路径、`geometry::makeCube(...)` 的索引绘制；
2. **两个 pass（shadow + forward）**：验证 `RenderGraph` 的依赖分析、资源别名、屏障插入、`write_swapchain()` 与 per-pass 材质覆盖（ADR-014 / ADR-015）；
3. **自定义 `SyncPolicy`**：验证策略替换和契约测试；
4. **1000 个物体的性能对比**：验证 `CpuSorted` vs `GpuDriven` 的切换。

**这四个样本跑通，框架的"垂直切片"就算完整了**——不是功能完整，而是**契约完整**：每个选择点都有至少两个实现被验证过，每条契约都有测试覆盖，每个哲学信念都有样例印证。
