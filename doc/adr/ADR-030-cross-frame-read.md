# ADR-030: 跨帧资源读取（readCrossFrame）

| 项 | 内容 |
| --- | --- |
| 状态 | Accepted（2026-12-05） |
| 决策 | `PassBuilder::readCrossFrame` 声明跨帧读取：参与屏障与布局转换，但不建立帧内生产者依赖 |
| 影响 | `PassBuilder.h`、`GraphInternal`、`GraphValidator`、`samples/taa_demo`、`07` §7.1 |

## 上下文

TAA 等时间性技术需要读取**上一帧**写出的 history 纹理，同时本帧稍后把新结果写回同一
history。普通 `read()` 会建立“写 history 的 pass → 读 history 的 pass”边，而写 history
的 pass 又读取本帧的 TAA 输出，从而形成依赖环，`RenderGraph::compile()` 拒绝执行。

## 决策

- 新增 `PassBuilder::readCrossFrame(ResourceHandle)`：记录一次读访问（参与屏障规划与布局
  转换），但**不参与帧内依赖边构建**。
- `GraphValidator` 构建依赖边时跳过 cross-frame 读者，打破环；执行顺序仍由其它资源
  （例如本帧 TAA 输出）保证。
- 屏障规划仍以 `lastUsage()`（跨帧持久）为起点，因此 history 的跨帧布局转换正确。

## 备选方案

| 方案 | 做法 | 否决理由 |
| --- | --- | --- |
| A（采纳） | `readCrossFrame` | 最小、语义清晰，复用现有屏障/布局跟踪 |
| B | 双缓冲 ping-pong + 每帧重建图 | 资源重建与重编译开销大 |
| C | 图外手动 copy 更新 history | 与后端布局跟踪脱节，易产生布局不匹配 |

## 后果

- TAA 等时间性技术可在图内表达；`samples/taa_demo` 演示。
- 跨帧读取的资源必须每帧都由某个 pass 写回，否则读到过期数据；该语义由调用方负责。
- 公开 API 增加一个方法（pre-1.0，source-compatible）。

## 与五条信念的对照

- **契约先于实现**：跨帧读语义写入 `07` §7.1。
- **给选择不给决定**：默认 `read()` 仍建立依赖；只有显式 `readCrossFrame()` 才放宽。
