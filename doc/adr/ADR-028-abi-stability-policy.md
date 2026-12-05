# ADR-028: ABI 稳定性策略

| 项 | 内容 |
| --- | --- |
| 状态 | Accepted（2026-12-05） |
| 决策 | pre-1.0 不承诺稳定 ABI；固定 published ABI 范围、支持矩阵、语义化版本与弃用/ABI 破坏流程；权威实现见 `17-LOOM-ABI-POLICY.md` |
| 影响 | `README.md`、`doc/07-LOOM-DATA-CONTRACTS.md` §0.5、`doc/17-LOOM-ABI-POLICY.md`、`CHANGELOG.md`、`test/abi/*` |

## 上下文

项目到 0.6.0 时，公开库面与导出宏已收敛，`test/abi` 已冻结值类型布局、导出符号与工具链矩阵，并运行外部 consumer 冒烟。但 ABI 承诺此前散落在 README、`doc/17` 与 release notes 中，缺少一条把“范围 + 版本 + 弃用 + 破坏流程”固定下来的决策记录。

## 决策

- **范围**：published ABI = 核心 `loom` + 已发布辅助库（`loom-geometry`、`loom-text`、`loom-input`、`loom-animation`、`loom-scene`、`loom-effex`、`loom-manipulator`、`loom-importer`）。`loom-ui` / `loom-world` / `loom-field` / `loom-prototype-shaders` / samples / tests / golden / `src/private` **不在**范围内。
- **阶段**：pre-1.0 不承诺稳定 ABI；破坏性变更仍须回写 `doc/07`、走 ADR、更新 `04-LOOM-HELLOWORLD.md` 验收样本。
- **支持矩阵**：Windows 10/11 x64、MSVC 2022（VS 17.x）、C++20、MSVC 动态运行时、构建所用 Vulkan SDK；由 `abi_toolchain_matrix` 固定，漂移即失败。
- **形态**：长期门面 / 资源类遵循 ADR-019（pimpl / 不透明句柄）；公开值类型布局由 `test/abi/AbiContract.cpp` 在编译期冻结。
- **版本语义**：`MAJOR` = ABI 破坏；`MINOR` = 兼容新增与行为变更；`PATCH` = 兼容修复。弃用至少保留一个 minor 周期。
- **流程**：ABI 破坏变更需 ADR 记录原因、迁移路径、受影响符号与版本号，并在同一提交更新布局基线；release notes 标注范围与破坏项。

## 备选方案

| 方案 | 做法 | 否决理由 |
| --- | --- | --- |
| A（采纳） | pre-1.0 明确不承诺；1.0 起按 semver 冻结范围内 ABI | 与当前成熟度匹配，避免过早锁定实验库面 |
| B | 立即承诺全库稳定 ABI | `loom-ui` / `loom-world` 仍在演进，过早冻结会阻碍收敛 |
| C | 完全不设 ABI 门槛，只靠评审 | 缺少可验证门槛，破坏会静默扩散 |

## 后果

- ABI 承诺有了单一权威来源（`doc/17`）与决策记录（本 ADR）。
- `doc/07` §0.5、README 与 release notes 引用同一范围，必须保持一致。
- 1.0 时需复核支持矩阵与验证门槛，并将本 ADR 状态更新为“对 1.0 生效”。

## 与五条信念的对照

- **契约先于实现**：范围与版本规则先于代码冻结。
- **可调试性是架构的一部分**：导出、布局、工具链矩阵进入 CTest 硬门槛。
- **给选择，不给决定**：范围外库面保留演进自由，范围内库面提供稳定承诺。
