# Loom TODO

> 当前阶段：主库审查 P0/P1 已全部完成，无未完成项。
> 验证门槛：`cmake --build build --config Debug`、`ctest --test-dir build -C Debug`、`python tools/doc_check/doc_check.py --frozen`。

## 主库剩余问题

无。

## 规划中

- [x] 从 `loom` 析出独立几何创建库 `loom-geometry`，与 `loom-animation` 平级（顶层目录 `loom-geometry/`、CMake 目标 `loom::geometry`、公开头 `include/loom_ext/geometry/`）。
  - 迁出现有 `loom/include/loom/builtin/Meshes.h` / `src/resource/BuiltinMeshes.cpp` 的图元工厂，核心不再内置几何生成器。
  - 覆盖：三角形、四边形/平面、圆、椭圆、球、圆锥、圆柱、圆环（torus）等，并保留统一 `PrimitiveType` / `PrimitiveOptions` 入口。
  - 保留 `MeshData` 作为核心输入契约；几何库只依赖核心，不反向污染 `loom`。
  - 提供 `make*` 便捷函数与 `tryMake*` / `Expected` 错误路径；非法参数统一返回错误。
  - 补充几何库契约测试（拓扑、法线、UV、边界、非法参数）与 `loom-geometry` CMake/构建集成。
  - 处理兼容性：提供临时兼容层或迁移样例，避免现有 `loom::builtin::meshes` 调用点一次性失效。
  - 更新 `doc/10-LOOM-LIBRARY-STRUCTURE.md`、`doc/05-LOOM-ARCHITECTURE.md`、`samples` 引用与 `loom::geometry` 命名空间说明。
- [x] 梳理并收敛 `loom/src` 中的游离自由函数：把逻辑上属于某个类的实现迁入该类（成员/静态/私有辅助），功能接近的自由函数合并为便利函数。
  - [x] `Renderer.cpp` 内部辅助已迁入 `Renderer::Impl` 静态函数；`TextureService` layout/adopt 已迁入私有静态/成员；`CullPolicies` 已收敛到 `FrustumCuller`；`SubmitPolicies` 已收敛到 `SubmitPolicyHelpers`。
  - [x] 剩余候选：`VulkanCommandBuffer.cpp` 的 descriptor/uniform 辅助、`VulkanMaterial.cpp` 的 shader/sampler/material 创建、`VulkanGraphBackend.cpp` 的 Vulkan 转换辅助、`VulkanContext.cpp` 的转换/校验辅助、`MeshData.cpp` 的内部构造/校验辅助。
  - [x] 保持公开 API 与 ADR 契约：`create*Policy()`、`mesh_data::from*` 等明确设计为工厂/值构造入口的自由函数不强行变成成员；必要时只做薄封装。
  - 验收：无行为变化；更新契约测试；`cmake --build`、`ctest`、`doc_check --frozen` 全部通过。

## 测试缺口

无。
