#pragma once

#include <loom/Material.h>
#include <loom/PassBuilder.h>
#include <loom/MeshData.h>
#include <loom/ResourceDesc.h>

#include <vulkan/vulkan.h>

namespace loom::detail {

inline VkFormat toVulkanFormat(TextureFormat format) noexcept {
    switch (format) {
        case TextureFormat::RGBA8_UNORM:
            return VK_FORMAT_R8G8B8A8_UNORM;
        case TextureFormat::RGBA8_SRGB:
            return VK_FORMAT_R8G8B8A8_SRGB;
        case TextureFormat::RGBA16_FLOAT:
            return VK_FORMAT_R16G16B16A16_SFLOAT;
        case TextureFormat::RGBA32_FLOAT:
            return VK_FORMAT_R32G32B32A32_SFLOAT;
        case TextureFormat::R8_UNORM:
            return VK_FORMAT_R8_UNORM;
        case TextureFormat::RG8_UNORM:
            return VK_FORMAT_R8G8_UNORM;
        case TextureFormat::BGRA8_UNORM:
            return VK_FORMAT_B8G8R8A8_UNORM;
        case TextureFormat::BGRA8_SRGB:
            return VK_FORMAT_B8G8R8A8_SRGB;
        case TextureFormat::R16_FLOAT:
            return VK_FORMAT_R16_SFLOAT;
        case TextureFormat::RG16_FLOAT:
            return VK_FORMAT_R16G16_SFLOAT;
    }
    return VK_FORMAT_R8G8B8A8_UNORM;
}

inline VkSampleCountFlagBits toVulkanSampleCount(uint32_t sample_count) noexcept {
    switch (sample_count) {
        case 1:
            return VK_SAMPLE_COUNT_1_BIT;
        case 2:
            return VK_SAMPLE_COUNT_2_BIT;
        case 4:
            return VK_SAMPLE_COUNT_4_BIT;
        case 8:
            return VK_SAMPLE_COUNT_8_BIT;
        case 16:
            return VK_SAMPLE_COUNT_16_BIT;
        case 32:
            return VK_SAMPLE_COUNT_32_BIT;
        case 64:
            return VK_SAMPLE_COUNT_64_BIT;
        default:
            return VK_SAMPLE_COUNT_1_BIT;
    }
}

inline VkResolveModeFlagBits toVulkanResolveMode(DepthResolveMode mode) noexcept {
    switch (mode) {
        case DepthResolveMode::Average:
            return VK_RESOLVE_MODE_AVERAGE_BIT;
        case DepthResolveMode::Min:
            return VK_RESOLVE_MODE_MIN_BIT;
        case DepthResolveMode::Max:
            return VK_RESOLVE_MODE_MAX_BIT;
    }
    return VK_RESOLVE_MODE_AVERAGE_BIT;
}

inline uint32_t textureFormatBytes(TextureFormat format) noexcept {
    switch (format) {
        case TextureFormat::RGBA8_UNORM:
        case TextureFormat::RGBA8_SRGB:
            return 4;
        case TextureFormat::RGBA16_FLOAT:
            return 8;
        case TextureFormat::RGBA32_FLOAT:
            return 16;
        case TextureFormat::R8_UNORM:
            return 1;
        case TextureFormat::RG8_UNORM:
            return 2;
        case TextureFormat::BGRA8_UNORM:
        case TextureFormat::BGRA8_SRGB:
            return 4;
        case TextureFormat::R16_FLOAT:
            return 2;
        case TextureFormat::RG16_FLOAT:
            return 4;
    }
    return 4;
}

inline VkFormat toVulkanFormat(DepthFormat format) noexcept {
    switch (format) {
        case DepthFormat::D32:
            return VK_FORMAT_D32_SFLOAT;
        case DepthFormat::D24S8:
            return VK_FORMAT_D24_UNORM_S8_UINT;
        case DepthFormat::D32S8:
            return VK_FORMAT_D32_SFLOAT_S8_UINT;
    }
    return VK_FORMAT_D32_SFLOAT;
}

inline VkFormat toVulkanFormat(VertexFormat format) noexcept {
    switch (format) {
        case VertexFormat::FLOAT1:
            return VK_FORMAT_R32_SFLOAT;
        case VertexFormat::FLOAT2:
            return VK_FORMAT_R32G32_SFLOAT;
        case VertexFormat::FLOAT3:
            return VK_FORMAT_R32G32B32_SFLOAT;
        case VertexFormat::FLOAT4:
            return VK_FORMAT_R32G32B32A32_SFLOAT;
        case VertexFormat::UNORM8_1:
            return VK_FORMAT_R8_UNORM;
        case VertexFormat::UNORM8_2:
            return VK_FORMAT_R8G8_UNORM;
        case VertexFormat::UNORM8_4:
            return VK_FORMAT_R8G8B8A8_UNORM;
        case VertexFormat::UNORM16_1:
            return VK_FORMAT_R16_UNORM;
        case VertexFormat::UNORM16_2:
            return VK_FORMAT_R16G16_UNORM;
        case VertexFormat::UNORM16_4:
            return VK_FORMAT_R16G16B16A16_UNORM;
        case VertexFormat::SNORM8_1:
            return VK_FORMAT_R8_SNORM;
        case VertexFormat::SNORM8_2:
            return VK_FORMAT_R8G8_SNORM;
        case VertexFormat::SNORM8_4:
            return VK_FORMAT_R8G8B8A8_SNORM;
        case VertexFormat::UINT8_1:
            return VK_FORMAT_R8_UINT;
        case VertexFormat::UINT8_2:
            return VK_FORMAT_R8G8_UINT;
        case VertexFormat::UINT8_4:
            return VK_FORMAT_R8G8B8A8_UINT;
        case VertexFormat::UINT16_1:
            return VK_FORMAT_R16_UINT;
        case VertexFormat::UINT16_2:
            return VK_FORMAT_R16G16_UINT;
        case VertexFormat::UINT16_4:
            return VK_FORMAT_R16G16B16A16_UINT;
        case VertexFormat::UINT32_1:
            return VK_FORMAT_R32_UINT;
        case VertexFormat::UINT32_2:
            return VK_FORMAT_R32G32_UINT;
        case VertexFormat::UINT32_3:
            return VK_FORMAT_R32G32B32_UINT;
        case VertexFormat::UINT32_4:
            return VK_FORMAT_R32G32B32A32_UINT;
        case VertexFormat::UINT10_10_10_2:
            return VK_FORMAT_A2B10G10R10_UINT_PACK32;
    }
    return VK_FORMAT_R32G32B32_SFLOAT;
}

inline VkFilter toVulkanFilter(FilterMode mode) noexcept {
    return mode == FilterMode::Nearest ? VK_FILTER_NEAREST
                                       : VK_FILTER_LINEAR;
}

inline VkSamplerMipmapMode toVulkanMipmapMode(MipmapMode mode) noexcept {
    return mode == MipmapMode::Nearest ? VK_SAMPLER_MIPMAP_MODE_NEAREST
                                       : VK_SAMPLER_MIPMAP_MODE_LINEAR;
}

inline VkSamplerAddressMode toVulkanAddressMode(AddressMode mode) noexcept {
    switch (mode) {
        case AddressMode::Repeat:
            return VK_SAMPLER_ADDRESS_MODE_REPEAT;
        case AddressMode::MirroredRepeat:
            return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
        case AddressMode::ClampToEdge:
            return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        case AddressMode::ClampToBorder:
            return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
        case AddressMode::MirrorClampToEdge:
            return VK_SAMPLER_ADDRESS_MODE_MIRROR_CLAMP_TO_EDGE;
    }
    return VK_SAMPLER_ADDRESS_MODE_REPEAT;
}

inline VkPolygonMode toVulkanPolygon(PolygonMode mode) noexcept {
    switch (mode) {
        case PolygonMode::Fill:
            return VK_POLYGON_MODE_FILL;
        case PolygonMode::Line:
            return VK_POLYGON_MODE_LINE;
        case PolygonMode::Point:
            return VK_POLYGON_MODE_POINT;
    }
    return VK_POLYGON_MODE_FILL;
}

inline VkCullModeFlags toVulkanCull(CullMode mode) noexcept {
    switch (mode) {
        case CullMode::None:
            return VK_CULL_MODE_NONE;
        case CullMode::Back:
            return VK_CULL_MODE_BACK_BIT;
        case CullMode::Front:
            return VK_CULL_MODE_FRONT_BIT;
    }
    return VK_CULL_MODE_NONE;
}

inline VkBlendFactor toVulkanBlendFactor(BlendFactor factor) noexcept {
    switch (factor) {
        case BlendFactor::Zero:
            return VK_BLEND_FACTOR_ZERO;
        case BlendFactor::One:
            return VK_BLEND_FACTOR_ONE;
        case BlendFactor::SrcColor:
            return VK_BLEND_FACTOR_SRC_COLOR;
        case BlendFactor::OneMinusSrcColor:
            return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
        case BlendFactor::DstColor:
            return VK_BLEND_FACTOR_DST_COLOR;
        case BlendFactor::OneMinusDstColor:
            return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
        case BlendFactor::SrcAlpha:
            return VK_BLEND_FACTOR_SRC_ALPHA;
        case BlendFactor::OneMinusSrcAlpha:
            return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        case BlendFactor::DstAlpha:
            return VK_BLEND_FACTOR_DST_ALPHA;
        case BlendFactor::OneMinusDstAlpha:
            return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
        case BlendFactor::ConstantColor:
            return VK_BLEND_FACTOR_CONSTANT_COLOR;
        case BlendFactor::OneMinusConstantColor:
            return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR;
        case BlendFactor::ConstantAlpha:
            return VK_BLEND_FACTOR_CONSTANT_ALPHA;
        case BlendFactor::OneMinusConstantAlpha:
            return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA;
        case BlendFactor::SrcAlphaSaturate:
            return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
    }
    return VK_BLEND_FACTOR_ONE;
}

inline VkBlendOp toVulkanBlendOp(BlendOp op) noexcept {
    switch (op) {
        case BlendOp::Add:
            return VK_BLEND_OP_ADD;
        case BlendOp::Subtract:
            return VK_BLEND_OP_SUBTRACT;
        case BlendOp::ReverseSubtract:
            return VK_BLEND_OP_REVERSE_SUBTRACT;
        case BlendOp::Min:
            return VK_BLEND_OP_MIN;
        case BlendOp::Max:
            return VK_BLEND_OP_MAX;
    }
    return VK_BLEND_OP_ADD;
}

}  // namespace loom::detail
