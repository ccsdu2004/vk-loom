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

struct ImageViewDesc {
    uint32_t binding;
};

struct MaterialDesc {
    std::string vertex_shader;
    std::string fragment_shader;

    std::vector<UniformBufferDesc> uniform_buffers;
    std::vector<ImageViewDesc> image_views;

    bool      requires_depth = false;
    bool      depth_test     = true;
    bool      depth_write    = true;
    BlendMode blend_mode     = BlendMode::Opaque;
    CullMode  cull_mode      = CullMode::Back;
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

    PipelineHandle pipeline() const noexcept;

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
