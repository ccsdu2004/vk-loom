# Loom Hello World 样例文档

> 本文档演示如何用 Loom 渲染一个三角形。它同时是**框架的验收样本**：如果样例中的每一行代码都能在框架里找到对应声明、且写起来自然，说明接口设计成立；如果某一行写起来别扭，说明接口有问题，应回头修改。
>
> **本文档只使用 `LOOM_DATA_CONTRACTS.md` 和接口头文件中已定义的 API。** 若样例中出现的 API 在数据契约里找不到定义，那是数据契约的缺陷，应在数据契约里补齐，而非在样例文档中发明新 API。

------

## 1. 前置条件

| 项       | 要求                                                         |
| -------- | ------------------------------------------------------------ |
| 平台     | Windows / Linux / macOS                                      |
| 编译器   | 支持 C++20 的编译器（GCC 11+ / Clang 13+ / MSVC 19.30+）     |
| 图形 API | Vulkan 1.2+（`VK_KHR_timeline_semaphore` 或 1.2 核心）；动态渲染需 Vulkan 1.3+ 或 `VK_KHR_dynamic_rendering` |
| 依赖     | Loom 框架、GLFW（框架内部集成）、glm、glslangValidator 或 shaderc |

**平台回退**：若设备不支持动态渲染，`Profile::Simple` 自动回退到传统 RenderPass 后端；若设备不支持 Timeline Semaphore，自动回退到 Fence 数组同步。**使用者代码不需要修改。** 两条回退路径均已在 `LOOM_CHOICE_POINTS.md` 登记。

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

下表列出样例中出现的每个 API，以及它在 `LOOM_DATA_CONTRACTS.md` 或策略头文件中的定义位置。**这是本文档的前置条件——没有这张表，样例就是悬空的。**

| API                                                          | 定义位置                     |
| ------------------------------------------------------------ | ---------------------------- |
| `loom::App::create` / `create_mesh` / `create_material` / `draw` / `run` | `app.h`                      |
| `loom::Window::create(WindowDesc)` / `is_open` / `poll_events` | `window.h`                   |
| `loom::Renderer::create(Window&, Profile)`                   | `renderer.h`                 |
| `loom::Renderer::create_mesh(MeshData) -> MeshHandle`        | `renderer.h`                 |
| `loom::Renderer::create_material(MaterialDesc) -> MaterialHandle` | `renderer.h`                 |
| `loom::Renderer::draw(MeshHandle, MaterialHandle)`           | `renderer.h`                 |
| `loom::Renderer::draw(MeshHandle, MaterialHandle, const glm::mat4&)` | `renderer.h`                 |
| `loom::Renderer::submit(std::span<const RenderItem>)`        | `renderer.h`                 |
| `loom::Renderer::begin_frame() -> FrameContext`              | `renderer.h`                 |
| `loom::Renderer::end_frame()`                                | `renderer.h`                 |
| `loom::Renderer::set_submit_policy(...)`                     | `renderer.h`                 |
| `loom::Renderer::graph() -> RenderGraph&`                    | `renderer.h`                 |
| `loom::RenderGraph::clear()` / `add_pass` / `execute` / `export_dot` | `render_graph.h`             |
| `loom::MaterialDesc`（含 `vertex_shader` / `fragment_shader` / `uniform_buffers` / `image_views` / `requires_depth`） | `material_desc.h`（见 §6.1） |
| `loom::MeshData` / `loom::VertexLayout` / `loom::mesh_data::from_positions` / `from_interleaved` | `mesh_data.h`                |
| `loom::builtin::meshes::triangle()` / `cube()`               | `builtin/meshes.h`           |
| `loom::FrameContext::time()` / `timeline_value()` / `swapchain_image_index()` | `frame_context.h`            |
| `loom::Profile::Simple()` / `PresentPolicy` / `SubmitPolicy` | `profile.h` / `policy/*.h`   |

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
#include <loom/loom.h>
#include <loom/mesh_data.h>
#include <loom/builtin/meshes.h>

int main() {
    auto app = loom::App::create("Hello Loom");
    auto mesh = app.create_mesh(loom::builtin::meshes::triangle());
    auto material = app.create_material({
        .vertex_shader   = "shaders/triangle.vert.spv",
        .fragment_shader = "shaders/triangle.frag.spv",
    });
    app.run([&] { app.draw(mesh, material); });
}
```



**这一层验证"好用"**：6 行核心代码完成窗口、设备、交换链、渲染管线、同步、渲染循环的全部工作。`App` 内部使用 `Profile::Simple`，自动处理 descriptor 跳过、动态 viewport、默认 forward pass。

### 5.2 标准版：显式 `Renderer`（约 20 行）

```
#include <loom/loom.h>
#include <loom/window.h>
#include <loom/renderer.h>
#include <loom/mesh_data.h>
#include <loom/builtin/meshes.h>

int main() {
    auto window   = loom::Window::create({
        .title = "Hello Loom",
        .width = 1280,
        .height = 720,
    });
    auto renderer = loom::Renderer::create(window, loom::Profile::Simple());

    auto mesh = renderer.create_mesh(loom::builtin::meshes::triangle());

    auto material = renderer.create_material({
        .vertex_shader   = "shaders/triangle.vert.spv",
        .fragment_shader = "shaders/triangle.frag.spv",
    });

    while (window.is_open()) {
        window.poll_events();

        auto frame = renderer.begin_frame();
        renderer.draw(mesh, material);      // 语法糖，内部构造 RenderItem{mesh, material, identity, ...}
        renderer.end_frame();
    }
}
```



**这一层是核心 API**。`App` 只是它的便捷封装。`frame` 变量当前未使用，但保留它是为了让使用者知道 `FrameContext` 的存在——需要时间、时间线值或 image index 时直接取用。

**编译警告说明**：若开启 `-Wall -Wextra`，此处可用 `[[maybe_unused]] auto frame = renderer.begin_frame();`。文档保持原样，以便使用者看到 `FrameContext` 是 `begin_frame` 的返回值。

### 5.3 自定义顶点数据版

不使用 `builtin::meshes::triangle()`，自己提供顶点数据：

```
#include <loom/loom.h>
#include <loom/window.h>
#include <loom/renderer.h>
#include <loom/mesh_data.h>

int main() {
    auto window   = loom::Window::create({
        .title = "Hello Loom",
        .width = 1280,
        .height = 720,
    });
    auto renderer = loom::Renderer::create(window, loom::Profile::Simple());

    // 值语义 MeshData：原始字节 + 布局描述
    auto mesh = renderer.create_mesh(loom::mesh_data::from_positions({
        { 0.0f, -0.5f, 0.0f },
        { 0.5f,  0.5f, 0.0f },
        {-0.5f,  0.5f, 0.0f },
    }));

    auto material = renderer.create_material({
        .vertex_shader   = "shaders/triangle.vert.spv",
        .fragment_shader = "shaders/triangle.frag.spv",
    });

    while (window.is_open()) {
        window.poll_events();
        auto frame = renderer.begin_frame();
        renderer.draw(mesh, material);
        renderer.end_frame();
    }
}
```



**这一层展示 `MeshData` 的形态**：`from_positions` 内部构造 `VertexLayout{ stride=12, attributes=[{location=0, format=VEC3_FLOAT, offset=0}], input_rate=PerVertex }`，`vertex_data` 是 36 字节连续内存，可直接 `memcpy` 上传。

------

## 6. 核心类型定义（样例的前置依赖）

> 本节是样例的**依赖说明**，不是样例的一部分。它列出样例中用到、但在先前文档中未正式定义的字段，作为 `LOOM_DATA_CONTRACTS.md` 的补充。

### 6.1 `MaterialDesc`

```
struct UniformBufferDesc {
    uint32_t binding;
    uint32_t size;          // 字节数
};

struct ImageViewDesc {
    uint32_t binding;
    // 资源引用在实现阶段填充
};

struct MaterialDesc {
    // 必填
    std::string vertex_shader;
    std::string fragment_shader;

    // 可选：非空时激活 descriptor 系统
    std::vector<UniformBufferDesc> uniform_buffers;
    std::vector<ImageViewDesc>     image_views;

    // 可选：true 时激活 depth attachment
    bool requires_depth = false;

    // 其他字段（blend mode、cull mode、depth test 等）在实现阶段补充
};
```



**关键设计（ADR-003）** ：框架**不解析 SPIR-V 的反射信息**，descriptor 绑定完全依赖 `MaterialDesc` 的显式声明。理由：reflection 在 push constant、storage buffer、bindless 等复杂场景下不可靠，且会引入对 SPIRV-Reflect 或 glslang 运行时库的依赖。

### 6.2 `Renderer` 的 `draw` / `submit` / `graph`

```
class Renderer {
public:
    // 便捷 API：自动用 mesh.local_bounds 和 sort_key=0 构造 RenderItem
    void draw(MeshHandle mesh, MaterialHandle material);
    void draw(MeshHandle mesh, MaterialHandle material, const glm::mat4& world_transform);

    // 全控入口：需要自定义 sort_key / layer_mask / custom_data 时使用
    void submit(std::span<const RenderItem> items);

    // 图的访问：返回引用，在 Renderer 生命周期内有效
    RenderGraph& graph() noexcept;

    // 策略替换：必须在帧边界进行，替换时重新校验兼容性矩阵
    void set_submit_policy(std::unique_ptr<SubmitPolicy>);
    // ... 其他策略同理
};
```



**契约**：

- `draw` 是 `submit` 的语法糖，两者关系必须在文档中明示。
- `graph()` 返回的引用在 `Renderer` 生命周期内有效，**使用者不得持有跨帧引用**。
- `set_submit_policy` 等替换接口只在 `begin_frame` 之前、上一帧已结束时允许。替换时内部重新校验兼容性矩阵，非法组合直接拒绝。

### 6.3 `RenderGraph::clear`

```
class RenderGraph {
public:
    // 清除所有已声明的 pass 和资源，回到空图状态。
    // 用于替换 Profile::Simple 注入的默认 forward pass。
    void clear();

    void add_pass(std::string_view name, std::function<void(PassBuilder&)> declare);
    bool compile();
    void execute(CommandBuffer&, const FrameParams&);
    std::string export_dot() const;
};
```



------

## 7. 每一行的解释

以 5.2 标准版为例。

| 代码                                                | 对应概念                                   | 框架内部行为                                                 |
| --------------------------------------------------- | ------------------------------------------ | ------------------------------------------------------------ |
| `loom::Window::create({...})`                       | 平台层 `Window`                            | 创建 GLFW 窗口，注册 resize/close 回调。**不碰 Vulkan。**    |
| `loom::Renderer::create(window, profile)`           | 门面层 `Renderer`                          | 依次创建 `Device`（Instance / Surface / 物理逻辑设备 / 队列）、`SwapChain`、按 `Profile::Simple` 装配策略（Timeline + Auto + CpuSorted + DynamicRendering + Frustum + PerFrame + VSync + VMA），注入默认 `forward` pass |
| `renderer.create_mesh(builtin::meshes::triangle())` | 资源层 `MeshData` → `MeshHandle`           | 接收值语义 `MeshData`；创建 staging buffer 上传顶点；创建 device-local vertex buffer；返回 `OwnedResource<Mesh>` 句柄。**用户不调用任何 `vkCreateBuffer`。** |
| `renderer.create_material({...})`                   | 资源层 `MaterialDesc` → `MaterialHandle`   | 加载两个 SPIR-V 文件创建 `VkShaderModule`；**不解析 reflection**（ADR-003），descriptor 绑定完全依赖 `MaterialDesc` 的显式声明；检测到未声明 binding、未声明 depth 需求 → 跳过 descriptor 系统、跳过 depth attachment；创建 `VkPipelineLayout`（空）和 `VkPipeline`（动态 viewport/scissor） |
| `window.is_open()` / `poll_events()`                | 平台层 `Window`                            | 返回 `!glfwWindowShouldClose`；调用 `glfwPollEvents`；触发 resize 回调时把 `need_swapchain_recreate = true` 写到 `Renderer` |
| `renderer.begin_frame()`                            | 门面层 `Renderer` + `FrameContext`         | 等待当前帧的 `FrameSync`；`vkAcquireNextImageKHR`；更新 `FrameContext`（时间线值、image index、帧号、命令缓冲、elapsed time）；执行 `LifetimePolicy::collect_garbage(timeline_value)` |
| `renderer.draw(mesh, material)`                     | 门面层 `Renderer` 便捷 API                 | 构造 `RenderItem{ mesh, material, world_transform=identity, bounds=mesh.local_bounds, sort_key=0 }`，推入本帧 item 列表。**不立即发 draw。** |
| `renderer.end_frame()`                              | 门面层 `Renderer` + `RenderGraph::execute` | 调用默认 forward pass 的 `execute`；`SubmitPolicy::CpuSorted` **生成**按 `pipeline` 排序的绘制命令（`vkCmdBindVertexBuffers` + `vkCmdDraw`），录制到当前 `CommandBuffer`；`vkQueueSubmit` + `vkQueuePresentKHR` |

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
        .attributes = {{ location=0, format=VEC3_FLOAT, offset=0 }},
        .input_rate = PerVertex,
    },
    .local_bounds = BoundingBox{ .min={-0.5f,-0.5f,0}, .max={0.5f,0.5f,0} },
}
```



**`vertex_data` 是连续字节，`create_mesh` 直接 `memcpy` 上传**，不逐元素序列化。**没有 `VertexBase\*`、没有虚函数、没有指针追逐。**

### 🎯 决策 5：`builtin::meshes`

cpp

```
namespace loom::builtin::meshes {
    MeshData triangle();   // 纯位置，3 个顶点，无索引
    MeshData cube();       // 带法线，24 个顶点 + 36 个索引
}
```



`triangle()` **内部等价于** `from_positions({...})`，两者产出的 `MeshData` 在 `create_mesh` 面前完全等价。内置函数只是减少手写顶点的样板。**返回 `MeshData`，不返回 GPU 资源。**

------

## 9. CMakeLists.txt

```
cmake_minimum_required(VERSION 3.20)
project(hello_loom LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Vulkan REQUIRED)

# glm 是 header-only，很多系统没有提供 CMake config，优先 FetchContent
include(FetchContent)
FetchContent_Declare(glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG        1.0.1
)
FetchContent_MakeAvailable(glm)

add_subdirectory(loom)   # 或 find_package(loom REQUIRED)

add_executable(hello_loom src/main.cpp)

target_link_libraries(hello_loom PRIVATE
    loom::loom
    Vulkan::Vulkan
    glm::glm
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

`Window` 的 resize 回调把 `need_swapchain_recreate = true` 写到 `Renderer`。下一帧 `begin_frame` 检测到后：

1. 等待**正在使用旧 swapchain image 的帧**完成（具体等待哪些帧由 `SyncPolicy` 决定，`Profile::Simple` 的 Timeline 策略等待当前 image 对应的帧）；
2. 重建 `SwapChain`；
3. **不重建管线**（viewport/scissor 是动态状态）；
4. 重建 forward pass 的 attachment（color/depth，若已激活）；
5. 继续渲染。

用户代码不需要处理 resize。

### Q4：如果我要画 1000 个三角形怎么办？

```
while (window.is_open()) {
    window.poll_events();
    auto frame = renderer.begin_frame();

    float t = frame.time();
    for (int i = 0; i < 1000; ++i) {
        renderer.draw(mesh, material, compute_transform(i, t));
    }

    renderer.end_frame();
}
```



`renderer.draw` 是便捷 API，内部构造 `RenderItem` 推入列表。`CpuSortedSubmitPolicy` 按 `pipeline` 排序，减少状态切换。

当物体数量增长到 CPU 排序成为瓶颈时，在帧边界切换提交策略：

cpp

```
renderer.set_submit_policy(loom::SubmitPolicy::gpu_driven());
```



**注意**：`set_submit_policy` 必须在 `begin_frame` 之前、上一帧已结束时调用。框架会重新校验兼容性矩阵——`GpuDriven` 需要 `BackendPolicy::supports_compute_passes()`，若当前后端不支持会直接拒绝并报错。

### Q5：如果我要用自己的顶点格式怎么办？

```
struct MyVertex {
    float position[3];   // 用 float[3] 而非 glm::vec3，避免 GLM 对齐问题
    float normal[3];
    float uv[2];
};

auto mesh = renderer.create_mesh(loom::mesh_data::from_interleaved<MyVertex>(
    my_vertices,
    loom::VertexLayout{
        .stride = sizeof(MyVertex),
        .attributes = {
            { .location=0, .format=loom::VertexFormat::VEC3_FLOAT, .offset=offsetof(MyVertex, position) },
            { .location=1, .format=loom::VertexFormat::VEC3_FLOAT, .offset=offsetof(MyVertex, normal)   },
            { .location=2, .format=loom::VertexFormat::VEC2_FLOAT, .offset=offsetof(MyVertex, uv)       },
        },
        .input_rate = loom::VertexInputRate::PerVertex,
    }
));
```



**注意 GLM 对齐**：若使用 `glm::vec3` 且定义了 `GLM_FORCE_ALIGNED_GENTYPES`，`sizeof(MyVertex)` 会因 16 字节对齐而变大，`offsetof` 也不再是预期值。上述样例用 `float[3]` 规避。若坚持用 `glm::vec3`，需定义 `GLM_FORCE_PACKED`。

**`from_interleaved` 的契约**：当 `sizeof(MyVertex) == layout.stride` 时，内部是一次 `memcpy`；否则逐元素按 `stride` 拷贝并零填充。**没有继承、没有虚函数、没有对象树。**

### Q6：如果我要自定义渲染管线（比如加一个 shadow pass）怎么办？

```
renderer.graph().clear();   // 清空 Profile::Simple 注入的默认 forward pass

renderer.graph().add_pass("shadow", [](loom::PassBuilder& p) {
    auto depth = p.create_depth("shadow_map", loom::TextureFormat::D32);
    p.write(depth);
    // ... 配置 shadow 的提交策略
});

renderer.graph().add_pass("forward", [](loom::PassBuilder& p) {
    p.read("shadow_map");
    auto color = p.create_texture("color", loom::TextureFormat::RGBA8_SRGB);
    p.write(color);
    p.submit_items();
});
```



默认 forward pass 是 `Profile::Simple` 注入的，`clear()` 后可以完全自定义。这是"默认值有主见，但可覆盖"的体现。

### Q7：shader 文件找不到 / 创建资源失败怎么办？

框架在所有资源创建接口上返回 `Expected<T, Error>`（类型定义在 `LOOM_DATA_CONTRACTS.md` 的"错误处理"章节）：

```
auto mesh_result = renderer.create_mesh(loom::builtin::meshes::triangle());
if (!mesh_result) {
    std::cerr << "create_mesh failed: " << mesh_result.error().message << "\n";
    return 1;
}
auto mesh = *mesh_result;
```



- `Renderer` 显式 API 返回 `Expected<T>`，使用者显式处理，适合产品代码；
- `App` 封装的默认行为是"打印错误并退出"，适合原型；
- 两种入口行为一致：**创建失败时不崩溃，返回明确的错误信息**。

------

## 12. 下一步

这个样例跑通后，下一个验收样本应该是：

1. **带纹理的立方体**：验证 descriptor 系统激活、`MaterialDesc::image_views` 路径、`builtin::meshes::cube()` 的索引绘制；
2. **两个 pass（shadow + forward）**：验证 `RenderGraph` 的依赖分析、资源别名、屏障插入；
3. **自定义 `SyncPolicy`**：验证策略替换和契约测试；
4. **1000 个物体的性能对比**：验证 `CpuSorted` vs `GpuDriven` 的切换。

**这四个样本跑通，框架的"垂直切片"就算完整了**——不是功能完整，而是**契约完整**：每个选择点都有至少两个实现被验证过，每条契约都有测试覆盖，每个哲学信念都有样例印证。