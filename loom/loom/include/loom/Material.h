#pragma once

#include <loom/Export.h>

#include <loom/Error.h>
#include <loom/MeshData.h>
#include <loom/ResourceDesc.h>
#include <loom/ResourceHandle.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace loom {

namespace detail {
class ResourceFactory;
}

enum class BlendMode : uint8_t {
    Opaque,
    AlphaBlend,
    Additive,
    PremultipliedAlpha,
    Multiply,
};

enum class BlendFactor : uint8_t {
    Zero,
    One,
    SrcColor,
    OneMinusSrcColor,
    DstColor,
    OneMinusDstColor,
    SrcAlpha,
    OneMinusSrcAlpha,
    DstAlpha,
    OneMinusDstAlpha,
    ConstantColor,
    OneMinusConstantColor,
    ConstantAlpha,
    OneMinusConstantAlpha,
    SrcAlphaSaturate,
};

enum class BlendOp : uint8_t {
    Add,
    Subtract,
    ReverseSubtract,
    Min,
    Max,
};

struct LOOM_API BlendState {
    bool        enable = true;
    BlendFactor src_color = BlendFactor::SrcAlpha;
    BlendFactor dst_color = BlendFactor::OneMinusSrcAlpha;
    BlendOp     color_op = BlendOp::Add;
    BlendFactor src_alpha = BlendFactor::One;
    BlendFactor dst_alpha = BlendFactor::OneMinusSrcAlpha;
    BlendOp     alpha_op = BlendOp::Add;
};

enum class CullMode : uint8_t {
    None,
    Back,
    Front,
};

enum class PolygonMode : uint8_t {
    Fill,
    Line,
    Point,
};

struct LOOM_API UniformBufferDesc {
    uint32_t binding;
    uint32_t size;
};

struct LOOM_API StorageBufferDesc {
    uint32_t binding;
};

struct LOOM_API UniformTexelBufferDesc {
    uint32_t      binding;
    TextureFormat format = TextureFormat::RGBA8_UNORM;
};

struct LOOM_API StorageTexelBufferDesc {
    uint32_t      binding;
    TextureFormat format = TextureFormat::RGBA8_UNORM;
};

enum class FilterMode : uint8_t {
    Nearest,
    Linear,
};

enum class MipmapMode : uint8_t {
    Nearest,
    Linear,
};

enum class AddressMode : uint8_t {
    Repeat,
    MirroredRepeat,
    ClampToEdge,
    ClampToBorder,
    MirrorClampToEdge,
};

struct LOOM_API SamplerDesc {
    FilterMode  mag_filter = FilterMode::Linear;
    FilterMode  min_filter = FilterMode::Linear;
    MipmapMode  mipmap_mode = MipmapMode::Linear;
    AddressMode address_u = AddressMode::Repeat;
    AddressMode address_v = AddressMode::Repeat;
    AddressMode address_w = AddressMode::Repeat;
    float       min_lod = 0.0f;
    float       max_lod = 1000.0f;
    float       mip_lod_bias = 0.0f;
    uint32_t    max_anisotropy = 1;
    bool        anisotropy_enable = false;
};

struct LOOM_API ImageViewDesc {
    uint32_t    binding;
    // Descriptor count. Set this to the number of texture array elements when
    // the shader declares a fixed-size sampler array.
    uint32_t    descriptor_count = 1;
    SamplerDesc sampler{};
    // Optional per-element samplers. When set, element i uses
    // element_samplers[i] (falling back to `sampler` past the end).
    std::vector<SamplerDesc> element_samplers;
    // When true and descriptor indexing is supported, the binding is declared
    // as a runtime sampler array with `max_descriptors` elements. Unsupported
    // devices fall back to a single descriptor.
    bool        runtime_array = false;
    uint32_t    max_descriptors = 256;
};

struct LOOM_API StorageImageDesc {
    uint32_t      binding = 0;
    TextureFormat format = TextureFormat::RGBA8_UNORM;
    bool          runtime_array = false;
    uint32_t      max_descriptors = 256;
};

struct LOOM_API InputAttachmentDesc {
    uint32_t      binding = 0;
    TextureFormat format = TextureFormat::RGBA8_UNORM;
};

struct LOOM_API PushConstantRangeDesc {
    uint32_t offset;
    uint32_t size;
};

enum class CompareOp : uint8_t {
    Never,
    Less,
    Equal,
    LessOrEqual,
    Greater,
    NotEqual,
    GreaterOrEqual,
    Always,
};

enum class StencilOp : uint8_t {
    Keep,
    Zero,
    Replace,
    IncrementClamp,
    DecrementClamp,
    Invert,
    IncrementWrap,
    DecrementWrap,
};

struct LOOM_API StencilState {
    bool      enable = true;
    CompareOp compare = CompareOp::Always;
    StencilOp fail = StencilOp::Keep;
    StencilOp pass = StencilOp::Keep;
    StencilOp depth_fail = StencilOp::Keep;
    uint8_t   read_mask = 0xFF;
    uint8_t   write_mask = 0xFF;
};

struct LOOM_API MaterialDesc {
    std::string vertex_shader;
    std::string fragment_shader;
    std::string geometry_shader;
    std::string tessellation_control_shader;
    std::string tessellation_evaluation_shader;

    // Optional: when set, this is a compute material and must not declare
    // graphics shader stages.
    std::string compute_shader;

    std::vector<UniformBufferDesc>     uniform_buffers;
    std::vector<StorageBufferDesc>     storage_buffers;
    std::vector<UniformTexelBufferDesc> uniform_texel_buffers;
    std::vector<StorageTexelBufferDesc> storage_texel_buffers;
    std::vector<ImageViewDesc>         image_views;
    // Storage image bindings (compute or fragment). Textures must be created
    // with TextureDesc::storage_image.
    std::vector<StorageImageDesc>      storage_images;
    // Legacy render pass only. Order defines the subpass input attachment
    // order and must match the graph pass inputAttachment() declaration.
    std::vector<InputAttachmentDesc>   input_attachments;
    std::vector<PushConstantRangeDesc> push_constants;

    // Optional storage buffer binding that receives one world transform per
    // submitted item (shader indexes it with gl_InstanceIndex). -1 disables.
    int32_t   item_transform_buffer_binding = -1;

    // Optional per-instance vertex stream. When set, binding 1 is reserved for
    // the instance buffer and instance attributes are read from it.
    std::optional<VertexLayout> instance_layout;

    bool      requires_depth = false;
    bool      depth_test     = true;
    bool      depth_write    = true;
    // Requires a depth/stencil attachment in the pass. The stencil reference
    // is dynamic (CommandBuffer::setStencilReference).
    std::optional<StencilState> stencil;
    BlendMode   blend_mode     = BlendMode::Opaque;
    // When set, overrides blend_mode with explicit color/alpha factors and
    // operations.
    std::optional<BlendState> blend_state;
    CullMode    cull_mode      = CullMode::Back;
    PolygonMode polygon_mode   = PolygonMode::Fill;
    float       line_width     = 1.0f;
    uint32_t    viewport_count = 1;
    uint32_t    patch_control_points = 3;

    // Uses VK_KHR_push_descriptor instead of a pooled descriptor set when the
    // device supports it.
    bool push_descriptors = false;
};

class LOOM_API Material {
public:
    ~Material();

    Material(Material&&) noexcept;
    // Move assignment would destroy an existing GPU-backed Impl outside the
    // renderer's deletion queue; it is intentionally disabled.
    Material& operator=(Material&&) noexcept = delete;

    Material(const Material&) = delete;
    Material& operator=(const Material&) = delete;

    Expected<void, Error> setTexture(uint32_t binding, TextureHandle texture);
    // Binds one or more textures to a combined image sampler binding. The
    // count must match ImageViewDesc::descriptor_count when that is greater
    // than one.
    Expected<void, Error> setTextures(
        uint32_t binding, std::span<const TextureHandle> textures);
    Expected<void, Error> setUniform(uint32_t binding,
                                     std::span<const std::byte> data);
    Expected<void, Error> setStorage(uint32_t binding, BufferHandle buffer);
    Expected<void, Error> setBufferView(uint32_t binding,
                                        BufferViewHandle view);
    Expected<void, Error> setInputAttachment(uint32_t binding,
                                             TextureHandle texture);
    Expected<void, Error> setStorageImage(uint32_t binding,
                                          TextureHandle texture);
    Expected<void, Error> setStorageImages(
        uint32_t binding, std::span<const TextureHandle> textures);
    Expected<void, Error> setPushConstants(std::span<const std::byte> data);

    PipelineHandle pipeline() const noexcept;
    // Returns a deep copy that remains valid after later material mutations.
    std::vector<std::byte> pushConstantData() const;

    // True when `binding` is declared as a uniform buffer in MaterialDesc.
    bool declaresUniform(uint32_t binding) const noexcept;

    // Storage binding that receives per-item world transforms, or -1.
    int32_t itemTransformBinding() const noexcept;

    // Maximum number of element samplers/textures for a declared image view.
    uint32_t samplerCapacity(uint32_t binding) const noexcept;

    struct Binding {
        uint32_t                    binding = 0;
        ResourceHandle              resource;
        std::vector<std::byte>      uniform_data;
        std::vector<TextureHandle>  textures;
        BufferViewHandle            buffer_view;
        bool                        input_attachment = false;
        bool                        storage_image = false;
    };

    // Returns a deep copy that remains valid after later material mutations.
    std::vector<Binding> bindings() const;

    // Backend-facing deep snapshot. Safe to retain after the internal lock is
    // released.
    struct BindingSnapshot {
        uint32_t                 binding = 0;
        ResourceHandle           resource;
        std::vector<std::byte>   uniform_data;
        std::vector<TextureHandle> textures;
        BufferViewHandle         buffer_view;
        bool                     input_attachment = false;
        bool                     storage_image = false;
    };
    std::vector<BindingSnapshot> bindingSnapshot() const;
    std::vector<std::byte> pushConstantsSnapshot() const;

    // Backend-facing reuse overloads. Element storage is retained across
    // calls so per-bind paths avoid allocating a fresh snapshot.
    void bindingSnapshot(std::vector<BindingSnapshot>& out) const;
    void pushConstantsSnapshot(std::vector<std::byte>& out) const;

private:
    struct Impl;

    explicit Material(std::unique_ptr<Impl> impl) noexcept;

    friend class detail::ResourceFactory;

    std::unique_ptr<Impl> impl_;
};

}  // namespace loom
