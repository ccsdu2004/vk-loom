# ADR-027: Descriptor indexing 与 runtime sampler array

| 项 | 内容 |
| --- | --- |
| 状态 | Accepted（2026-11-19） |
| 决策 | `ImageViewDesc::runtime_array` + partially bound；`element_samplers` 逐元素采样器；`MaterialDesc::storage_images` runtime 数组；能力门控与回退 |
| 影响 | `MaterialDesc`、`TextureDesc`、`VulkanMaterial`、`VulkanCommandBuffer`、`DeviceCapabilities`、samples、`RendererContract` |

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
- `ImageViewDesc::element_samplers` 为数组元素提供独立采样器；未提供时回退
  到 binding 共享的 `sampler`。
- `MaterialDesc::storage_images` 声明 `VK_DESCRIPTOR_TYPE_STORAGE_IMAGE`，
  支持固定/运行数组；`TextureDesc::storage_image` 为用户纹理添加
  `VK_IMAGE_USAGE_STORAGE_BIT`。graph 的 `writeStorage()` 产生
  GENERAL / compute 屏障。
- runtime array 在支持时附加 UPDATE_AFTER_BIND binding/pool 标志；
  `DeviceCapabilities::descriptor_indexing_update_after_bind` 暴露能力。
- `Renderer::updateMaterialSamplers()` 在帧外替换逐元素 sampler，等待设备后
  销毁旧 sampler；`Material::samplerCapacity()` 给出上限。
- `Material::setTextures` / `setStorageImages` 允许元素数不超过
  `max_descriptors`；未写入槽位保持 partially bound。
- 不支持时按单 descriptor 回退，`setTextures` 仍按固定数组规则校验。
- `samples/descriptor_indexing` 使用 `GL_EXT_nonuniform_qualifier` 采样
  runtime 数组，并校验两种纹理都被命中。

## 后果

- 材质可以在运行时绑定可变数量的采样纹理与存储图像。
- 采样器与存储图像都可在同一 descriptor set 内按元素区分；跨 binding 的
  sampler 复用与 storage image 格式校验仍由调用方负责。
