# ADR-027: Descriptor indexing 与 runtime sampler array

| 项 | 内容 |
| --- | --- |
| 状态 | Accepted（2026-11-19） |
| 决策 | `ImageViewDesc::runtime_array` + partially bound；能力门控，不支持时回退单 descriptor |
| 影响 | `MaterialDesc`、`VulkanMaterial`、`DeviceCapabilities`、samples、`RendererContract` |

## 上下文

`MaterialDesc::image_views` 只能声明固定数量的 combined image sampler。
固定数组需要在编译期确定大小，无法表达 bindless / runtime 纹理表，也没有
能力门控与回退路径。

## 决策

- 设备创建时查询并启用 `runtimeDescriptorArray`、
  `descriptorBindingPartiallyBound` 与
  `shaderSampledImageArrayNonUniformIndexing`；`LOOM_DISABLE_DESCRIPTOR_INDEXING`
  可强制关闭。
- `DeviceCapabilities` 暴露 `descriptor_indexing` 与
  `runtime_descriptor_array`。
- `ImageViewDesc` 新增 `runtime_array` / `max_descriptors`。支持时 descriptor
  set layout 使用 `max_descriptors` 作为数组长度，并通过
  `VkDescriptorSetLayoutBindingFlagsCreateInfo` 设置
  `VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT`；pool 按最大数量分配。
- `Material::setTextures` 允许元素数不超过 `max_descriptors`；未写入槽位保持
  partially bound。
- 不支持时按单 descriptor 回退，`setTextures` 仍按固定数组规则校验。
- `samples/descriptor_indexing` 使用 `GL_EXT_nonuniform_qualifier` 采样
  runtime 数组，并校验两种纹理都被命中。

## 后果

- 材质可以在运行时绑定可变数量的采样纹理。
- 目前一个 binding 共享一个 sampler；per-element sampler 与 storage image
  bindless 留待后续扩展。
