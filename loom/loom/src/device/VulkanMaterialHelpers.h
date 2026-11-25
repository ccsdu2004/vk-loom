#pragma once

#include "VulkanConversions.h"

#include <loom/Error.h>
#include <loom/Material.h>

#include <vulkan/vulkan.h>

#include <algorithm>
#include <cstddef>
#include <fstream>
#include <string>
#include <vector>

namespace loom::detail {

// Pure Vulkan material helpers: SPIR-V loading, shader modules and samplers.
// Kept separate from createVulkanMaterial() so pipeline/descriptor assembly
// does not also own file I/O and conversion details.
class VulkanMaterialHelpers final {
public:
    static Expected<std::vector<std::byte>, Error> readSpirv(
        const std::string& path) {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        if (!file) {
            return Error{Error::Code::ShaderFileNotFound,
                         "create_material: cannot open shader '" + path + "'"};
        }

        const std::streamsize size = file.tellg();
        if (size <= 0 || (size % 4) != 0) {
            return Error{Error::Code::ShaderCompileFailed,
                         "create_material: shader '" + path +
                             "' is not valid SPIR-V"};
        }

        std::vector<std::byte> bytes(static_cast<size_t>(size));
        file.seekg(0, std::ios::beg);
        if (!file.read(reinterpret_cast<char*>(bytes.data()), size)) {
            return Error{Error::Code::ShaderFileNotFound,
                         "create_material: cannot read shader '" + path + "'"};
        }
        return bytes;
    }

    static Expected<VkShaderModule, Error> createShaderModule(
        VkDevice device, const std::vector<std::byte>& bytes,
        const std::string& path) {
        VkShaderModuleCreateInfo create_info{};
        create_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        create_info.codeSize = bytes.size();
        create_info.pCode =
            reinterpret_cast<const uint32_t*>(bytes.data());

        VkShaderModule module = VK_NULL_HANDLE;
        const VkResult result =
            vkCreateShaderModule(device, &create_info, nullptr, &module);
        if (result != VK_SUCCESS) {
            return Error{Error::Code::ShaderCompileFailed,
                         "create_material: vkCreateShaderModule failed for '" +
                             path + "'"};
        }
        return module;
    }

    static VkBuffer toBuffer(void* handle) noexcept {
        return reinterpret_cast<VkBuffer>(handle);
    }

    static VkDeviceMemory toMemory(void* handle) noexcept {
        return reinterpret_cast<VkDeviceMemory>(handle);
    }

    static VkSampler createSampler(VkDevice device, const SamplerDesc& desc,
                                   bool anisotropy_supported,
                                   float max_anisotropy) noexcept {
        VkSamplerCreateInfo sampler_info{};
        sampler_info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        sampler_info.magFilter = toVulkanFilter(desc.mag_filter);
        sampler_info.minFilter = toVulkanFilter(desc.min_filter);
        sampler_info.mipmapMode = toVulkanMipmapMode(desc.mipmap_mode);
        sampler_info.addressModeU = toVulkanAddressMode(desc.address_u);
        sampler_info.addressModeV = toVulkanAddressMode(desc.address_v);
        sampler_info.addressModeW = toVulkanAddressMode(desc.address_w);
        sampler_info.mipLodBias = desc.mip_lod_bias;
        sampler_info.minLod = desc.min_lod;
        sampler_info.maxLod = desc.max_lod;
        if (desc.anisotropy_enable && anisotropy_supported) {
            sampler_info.anisotropyEnable = VK_TRUE;
            const float requested = static_cast<float>(
                desc.max_anisotropy == 0 ? 1 : desc.max_anisotropy);
            sampler_info.maxAnisotropy =
                std::max(1.0f, std::min(requested, max_anisotropy));
        }

        VkSampler sampler = VK_NULL_HANDLE;
        if (vkCreateSampler(device, &sampler_info, nullptr, &sampler) !=
            VK_SUCCESS) {
            return VK_NULL_HANDLE;
        }
        return sampler;
    }
};

}  // namespace loom::detail
