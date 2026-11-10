#pragma once

#include <loom/Error.h>
#include <loom/ResourceHandle.h>

#include <cstddef>
#include <cstdint>
#include <memory>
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
    uint32_t binding;
};

struct PushConstantRangeDesc {
    uint32_t offset;
    uint32_t size;
};

struct MaterialDesc {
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
    std::vector<ImageViewDesc>         image_views;
    std::vector<PushConstantRangeDesc> push_constants;

    // Optional storage buffer binding that receives one world transform per
    // submitted item (shader indexes it with gl_InstanceIndex). -1 disables.
    int32_t   item_transform_buffer_binding = -1;

    bool      requires_depth = false;
    bool      depth_test     = true;
    bool      depth_write    = true;
    BlendMode blend_mode     = BlendMode::Opaque;
    CullMode  cull_mode      = CullMode::Back;
    uint32_t  patch_control_points = 3;
};

class Material {
public:
    ~Material();

    Material(Material&&) noexcept;
    Material& operator=(Material&&) noexcept;

    Material(const Material&) = delete;
    Material& operator=(const Material&) = delete;

    Expected<void, Error> setTexture(uint32_t binding, TextureHandle texture);
    Expected<void, Error> setUniform(uint32_t binding,
                                     std::span<const std::byte> data);
    Expected<void, Error> setStorage(uint32_t binding, BufferHandle buffer);
    Expected<void, Error> setPushConstants(std::span<const std::byte> data);

    PipelineHandle pipeline() const noexcept;
    std::span<const std::byte> pushConstantData() const noexcept;

    // True when `binding` is declared as a uniform buffer in MaterialDesc.
    bool declaresUniform(uint32_t binding) const noexcept;

    // Storage binding that receives per-item world transforms, or -1.
    int32_t itemTransformBinding() const noexcept;

    struct Binding {
        uint32_t                   binding;
        ResourceHandle             resource;
        std::span<const std::byte> uniform_data;
    };

    std::span<const Binding> bindings() const noexcept;

private:
    struct Impl;

    explicit Material(std::unique_ptr<Impl> impl) noexcept;

    friend class detail::ResourceFactory;

    std::unique_ptr<Impl> impl_;
};

}  // namespace loom
