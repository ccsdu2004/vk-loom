#include "VulkanGraphBackend.h"

#include "VulkanCommandBuffer.h"
#include "VulkanContext.h"

#include <loom/internal/Buffer.h>
#include <loom/internal/Texture.h>

#include <algorithm>
#include <cstdio>

namespace loom::detail {
namespace {

VkImageLayout layoutFor(GraphResourceUsage usage,
                        VkImageAspectFlags aspect) noexcept {
    switch (usage) {
        case GraphResourceUsage::Undefined:
            return VK_IMAGE_LAYOUT_UNDEFINED;
        case GraphResourceUsage::Sampled:
        case GraphResourceUsage::ShaderRead:
            return VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        case GraphResourceUsage::ColorAttachment:
            return VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        case GraphResourceUsage::DepthAttachment:
            if ((aspect & VK_IMAGE_ASPECT_DEPTH_BIT) == 0) {
                return VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            }
            return (aspect & VK_IMAGE_ASPECT_STENCIL_BIT) != 0
                       ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
                       : VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        case GraphResourceUsage::ShaderWrite:
            return VK_IMAGE_LAYOUT_GENERAL;
        case GraphResourceUsage::TransferSrc:
            return VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        case GraphResourceUsage::TransferDst:
            return VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        case GraphResourceUsage::Present:
            return VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    }
    return VK_IMAGE_LAYOUT_UNDEFINED;
}

VkPipelineStageFlags stagesFor(GraphResourceUsage usage) noexcept {
    switch (usage) {
        case GraphResourceUsage::Undefined:
            return VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        case GraphResourceUsage::Sampled:
        case GraphResourceUsage::ShaderRead:
            return VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                   VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        case GraphResourceUsage::ColorAttachment:
            return VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        case GraphResourceUsage::DepthAttachment:
            return VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                   VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        case GraphResourceUsage::ShaderWrite:
            return VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        case GraphResourceUsage::TransferSrc:
        case GraphResourceUsage::TransferDst:
            return VK_PIPELINE_STAGE_TRANSFER_BIT;
        case GraphResourceUsage::Present:
            return VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
    }
    return VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
}

VkAccessFlags accessFor(GraphResourceUsage usage, bool depth) noexcept {
    switch (usage) {
        case GraphResourceUsage::Undefined:
        case GraphResourceUsage::Present:
            return 0;
        case GraphResourceUsage::Sampled:
        case GraphResourceUsage::ShaderRead:
            return VK_ACCESS_SHADER_READ_BIT;
        case GraphResourceUsage::ColorAttachment:
            return VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                   VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        case GraphResourceUsage::DepthAttachment:
            return depth ? (VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT)
                         : (VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
        case GraphResourceUsage::ShaderWrite:
            return VK_ACCESS_SHADER_WRITE_BIT;
        case GraphResourceUsage::TransferSrc:
            return VK_ACCESS_TRANSFER_READ_BIT;
        case GraphResourceUsage::TransferDst:
            return VK_ACCESS_TRANSFER_WRITE_BIT;
    }
    return 0;
}

}  // namespace

VulkanGraphBackend::VulkanGraphBackend(VulkanContext& context) noexcept
    : context_(context) {}

VulkanGraphBackend::~VulkanGraphBackend() {
    if (context_.device() != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(context_.device());
    }
    for (auto& [token, texture] : textures_) {
        if (token != nullptr) {
            static_cast<Texture*>(const_cast<void*>(token))
                ->setNativeView(nullptr);
        }
        destroyTextureData(texture);
    }
    textures_.clear();
    for (auto& [token, buffer] : buffers_) {
        (void)token;
        destroyBufferData(buffer);
    }
    buffers_.clear();
}

VkFormat VulkanGraphBackend::toVulkanFormat(TextureFormat format) noexcept {
    switch (format) {
        case TextureFormat::RGBA8_UNORM:
            return VK_FORMAT_R8G8B8A8_UNORM;
        case TextureFormat::RGBA8_SRGB:
            return VK_FORMAT_R8G8B8A8_SRGB;
        case TextureFormat::RGBA16_FLOAT:
            return VK_FORMAT_R16G16B16A16_SFLOAT;
        case TextureFormat::RGBA32_FLOAT:
            return VK_FORMAT_R32G32B32A32_SFLOAT;
    }
    return VK_FORMAT_R8G8B8A8_UNORM;
}

VkFormat VulkanGraphBackend::toVulkanFormat(DepthFormat format) noexcept {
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

uint32_t VulkanGraphBackend::findMemoryType(
    VkPhysicalDevice physical_device, uint32_t type_bits,
    VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties memory_properties{};
    vkGetPhysicalDeviceMemoryProperties(physical_device, &memory_properties);
    for (uint32_t index = 0; index < memory_properties.memoryTypeCount; ++index) {
        if ((type_bits & (1u << index)) != 0 &&
            (memory_properties.memoryTypes[index].propertyFlags & properties) ==
                properties) {
            return index;
        }
    }
    return UINT32_MAX;
}

bool VulkanGraphBackend::createTexture(const void* token,
                                       const TextureDesc& desc) {
    const VkDevice device = context_.device();
    const uint32_t width = desc.width == 0 ? context_.extent().width
                                           : desc.width;
    const uint32_t height = desc.height == 0 ? context_.extent().height
                                             : desc.height;
    if (width == 0 || height == 0) {
        return false;
    }

    TextureData data;
    data.aspect = VK_IMAGE_ASPECT_COLOR_BIT;
    data.width = width;
    data.height = height;
    data.follow_swapchain = desc.width == 0 || desc.height == 0;
    data.texture_desc = desc;

    VkImageCreateInfo image_info{};
    image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image_info.imageType = VK_IMAGE_TYPE_2D;
    image_info.extent = {width, height, 1};
    image_info.mipLevels = std::max(desc.mip_levels, 1u);
    image_info.arrayLayers = std::max(desc.array_layers, 1u);
    image_info.format = toVulkanFormat(desc.format);
    data.format = image_info.format;
    image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
    image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    image_info.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                       VK_IMAGE_USAGE_SAMPLED_BIT |
                       VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                       VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    image_info.samples = VK_SAMPLE_COUNT_1_BIT;
    image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkResult result = VK_SUCCESS;
#if defined(LOOM_VMA_FOUND)
    if (context_.vmaAllocator() != VK_NULL_HANDLE) {
        VmaAllocationCreateInfo vma_info{};
        vma_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vma_info.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
        VmaAllocationInfo allocation_info{};
        result = vmaCreateImage(context_.vmaAllocator(), &image_info,
                                &vma_info, &data.image, &data.vma_allocation,
                                &allocation_info);
        data.memory = allocation_info.deviceMemory;
    } else
#endif
    {
        result = vkCreateImage(device, &image_info, nullptr, &data.image);
        if (result == VK_SUCCESS) {
            VkMemoryRequirements requirements{};
            vkGetImageMemoryRequirements(device, data.image, &requirements);
            const uint32_t memory_type = findMemoryType(
                context_.physicalDevice(), requirements.memoryTypeBits,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            if (memory_type == UINT32_MAX) {
                destroyTextureData(data);
                return false;
            }

            VkMemoryAllocateInfo allocate_info{};
            allocate_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
            allocate_info.allocationSize = requirements.size;
            allocate_info.memoryTypeIndex = memory_type;
            result = vkAllocateMemory(device, &allocate_info, nullptr,
                                      &data.memory);
            if (result == VK_SUCCESS) {
                result = vkBindImageMemory(device, data.image, data.memory, 0);
            }
        }
    }
    if (result != VK_SUCCESS) {
        destroyTextureData(data);
        return false;
    }

    VkImageViewCreateInfo view_info{};
    view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image = data.image;
    view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view_info.format = image_info.format;
    view_info.subresourceRange.aspectMask = data.aspect;
    view_info.subresourceRange.levelCount = image_info.mipLevels;
    view_info.subresourceRange.layerCount = image_info.arrayLayers;
    result = vkCreateImageView(device, &view_info, nullptr, &data.view);
    if (result != VK_SUCCESS) {
        destroyTextureData(data);
        return false;
    }

    if (token != nullptr) {
        static_cast<Texture*>(const_cast<void*>(token))
            ->setNativeView(reinterpret_cast<void*>(data.view));
    }
    textures_[token] = data;
    return true;
}

bool VulkanGraphBackend::createDepth(const void* token,
                                     const DepthDesc& desc) {
    const VkDevice device = context_.device();
    const uint32_t width = desc.width == 0 ? context_.extent().width
                                           : desc.width;
    const uint32_t height = desc.height == 0 ? context_.extent().height
                                             : desc.height;
    if (width == 0 || height == 0) {
        return false;
    }

    TextureData data;
    data.depth = true;
    data.width = width;
    data.height = height;
    data.follow_swapchain = desc.width == 0 || desc.height == 0;
    data.depth_desc = desc;
    const VkFormat format = toVulkanFormat(desc.format);
    data.format = format;
    data.aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
    if (format == VK_FORMAT_D24_UNORM_S8_UINT ||
        format == VK_FORMAT_D32_SFLOAT_S8_UINT) {
        data.aspect |= VK_IMAGE_ASPECT_STENCIL_BIT;
    }

    VkImageCreateInfo image_info{};
    image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image_info.imageType = VK_IMAGE_TYPE_2D;
    image_info.extent = {width, height, 1};
    image_info.mipLevels = 1;
    image_info.arrayLayers = 1;
    image_info.format = format;
    image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
    image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    image_info.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                       VK_IMAGE_USAGE_SAMPLED_BIT |
                       VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    image_info.samples = VK_SAMPLE_COUNT_1_BIT;
    image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkResult result = VK_SUCCESS;
#if defined(LOOM_VMA_FOUND)
    if (context_.vmaAllocator() != VK_NULL_HANDLE) {
        VmaAllocationCreateInfo vma_info{};
        vma_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        vma_info.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
        VmaAllocationInfo allocation_info{};
        result = vmaCreateImage(context_.vmaAllocator(), &image_info,
                                &vma_info, &data.image, &data.vma_allocation,
                                &allocation_info);
        data.memory = allocation_info.deviceMemory;
    } else
#endif
    {
        result = vkCreateImage(device, &image_info, nullptr, &data.image);
        if (result == VK_SUCCESS) {
            VkMemoryRequirements requirements{};
            vkGetImageMemoryRequirements(device, data.image, &requirements);
            const uint32_t memory_type = findMemoryType(
                context_.physicalDevice(), requirements.memoryTypeBits,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            if (memory_type == UINT32_MAX) {
                destroyTextureData(data);
                return false;
            }

            VkMemoryAllocateInfo allocate_info{};
            allocate_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
            allocate_info.allocationSize = requirements.size;
            allocate_info.memoryTypeIndex = memory_type;
            result = vkAllocateMemory(device, &allocate_info, nullptr,
                                      &data.memory);
            if (result == VK_SUCCESS) {
                result = vkBindImageMemory(device, data.image, data.memory, 0);
            }
        }
    }
    if (result != VK_SUCCESS) {
        destroyTextureData(data);
        return false;
    }

    VkImageViewCreateInfo view_info{};
    view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image = data.image;
    view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view_info.format = format;
    view_info.subresourceRange.aspectMask = data.aspect;
    view_info.subresourceRange.levelCount = 1;
    view_info.subresourceRange.layerCount = 1;
    result = vkCreateImageView(device, &view_info, nullptr, &data.view);
    if (result != VK_SUCCESS) {
        destroyTextureData(data);
        return false;
    }

    if (token != nullptr) {
        static_cast<Texture*>(const_cast<void*>(token))
            ->setNativeView(reinterpret_cast<void*>(data.view));
    }
    textures_[token] = data;
    return true;
}

bool VulkanGraphBackend::createBuffer(const void* token,
                                      const BufferDesc& desc) {
    const VkDevice device = context_.device();
    if (desc.size_bytes == 0) {
        return false;
    }

    BufferData data;
    data.size = static_cast<VkDeviceSize>(desc.size_bytes);

    VkBufferCreateInfo buffer_info{};
    buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    buffer_info.size = data.size;
    constexpr VkBufferUsageFlags kAllowedUsage =
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
        VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
        VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT |
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
        VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
        VK_BUFFER_USAGE_TRANSFER_DST_BIT;

    VkBufferUsageFlags requested =
        static_cast<VkBufferUsageFlags>(desc.usage_flags) & kAllowedUsage;
    if (requested == 0) {
        requested = kAllowedUsage;
    }
    buffer_info.usage = requested | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

#if defined(LOOM_VMA_FOUND)
    if (context_.vmaAllocator() != VK_NULL_HANDLE) {
        const bool host_visible =
            (requested & (VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                          VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT)) != 0;

        VmaAllocationCreateInfo vma_info{};
        if (host_visible) {
            vma_info.usage = VMA_MEMORY_USAGE_AUTO;
            vma_info.flags =
                VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                VMA_ALLOCATION_CREATE_MAPPED_BIT;
            vma_info.requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
        } else {
            vma_info.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
            vma_info.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
        }

        VmaAllocationInfo allocation_info{};
        const VkResult vma_result = vmaCreateBuffer(
            context_.vmaAllocator(), &buffer_info, &vma_info, &data.buffer,
            &data.vma_allocation, &allocation_info);
        if (vma_result != VK_SUCCESS) {
            return false;
        }
        data.memory = allocation_info.deviceMemory;
        data.mapped = allocation_info.pMappedData;

        if (token != nullptr) {
            auto* buffer = static_cast<Buffer*>(const_cast<void*>(token));
            buffer->setNativeHandle(reinterpret_cast<void*>(data.buffer));
            buffer->setNativeMemory(reinterpret_cast<void*>(data.memory));
            buffer->setMappedData(data.mapped);
            buffer->setSizeBytes(static_cast<uint64_t>(data.size));
        }

        buffers_[token] = data;
        return true;
    }
#endif

    VkResult result =
        vkCreateBuffer(device, &buffer_info, nullptr, &data.buffer);
    if (result != VK_SUCCESS) {
        return false;
    }

    VkMemoryRequirements requirements{};
    vkGetBufferMemoryRequirements(device, data.buffer, &requirements);

    const bool gpu_writable =
        (requested & (VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                      VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT)) != 0;
    const VkMemoryPropertyFlags host_visible =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
        VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    uint32_t memory_type = findMemoryType(
        context_.physicalDevice(), requirements.memoryTypeBits, host_visible);
    if (memory_type == UINT32_MAX) {
        memory_type = findMemoryType(context_.physicalDevice(),
                                     requirements.memoryTypeBits,
                                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    }
    if (memory_type == UINT32_MAX) {
        destroyBufferData(data);
        return false;
    }

    VkMemoryAllocateInfo allocate_info{};
    allocate_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocate_info.allocationSize = requirements.size;
    allocate_info.memoryTypeIndex = memory_type;
    result = vkAllocateMemory(device, &allocate_info, nullptr, &data.memory);
    if (result != VK_SUCCESS) {
        destroyBufferData(data);
        return false;
    }
    result = vkBindBufferMemory(device, data.buffer, data.memory, 0);
    if (result != VK_SUCCESS) {
        destroyBufferData(data);
        return false;
    }

    if (gpu_writable) {
        void* mapped = nullptr;
        if (vkMapMemory(device, data.memory, 0, data.size, 0, &mapped) ==
            VK_SUCCESS) {
            data.mapped = mapped;
        }
    }

    if (token != nullptr) {
        auto* buffer = static_cast<Buffer*>(const_cast<void*>(token));
        buffer->setNativeHandle(reinterpret_cast<void*>(data.buffer));
        buffer->setNativeMemory(reinterpret_cast<void*>(data.memory));
        buffer->setMappedData(data.mapped);
        buffer->setSizeBytes(static_cast<uint64_t>(data.size));
    }

    buffers_[token] = data;
    return true;
}

void VulkanGraphBackend::destroyTextureData(TextureData& data) noexcept {
    if (data.view != VK_NULL_HANDLE) {
        vkDestroyImageView(context_.device(), data.view, nullptr);
    }
#if defined(LOOM_VMA_FOUND)
    if (data.vma_allocation != VK_NULL_HANDLE &&
        context_.vmaAllocator() != VK_NULL_HANDLE) {
        vmaDestroyImage(context_.vmaAllocator(), data.image,
                        data.vma_allocation);
        data = {};
        return;
    }
#endif
    if (data.image != VK_NULL_HANDLE) {
        vkDestroyImage(context_.device(), data.image, nullptr);
    }
    if (data.memory != VK_NULL_HANDLE) {
        vkFreeMemory(context_.device(), data.memory, nullptr);
    }
    data = {};
}

void VulkanGraphBackend::destroyBufferData(BufferData& data) noexcept {
#if defined(LOOM_VMA_FOUND)
    if (data.vma_allocation != VK_NULL_HANDLE &&
        context_.vmaAllocator() != VK_NULL_HANDLE) {
        vmaDestroyBuffer(context_.vmaAllocator(), data.buffer,
                         data.vma_allocation);
        data = {};
        return;
    }
#endif
    if (data.mapped != nullptr && data.memory != VK_NULL_HANDLE) {
        vkUnmapMemory(context_.device(), data.memory);
    }
    if (data.buffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(context_.device(), data.buffer, nullptr);
    }
    if (data.memory != VK_NULL_HANDLE) {
        vkFreeMemory(context_.device(), data.memory, nullptr);
    }
    data = {};
}

void VulkanGraphBackend::destroyTexture(const void* token) noexcept {
    auto found = textures_.find(token);
    if (found == textures_.end()) {
        return;
    }
    if (context_.device() != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(context_.device());
    }
    if (token != nullptr) {
        static_cast<Texture*>(const_cast<void*>(token))
            ->setNativeView(nullptr);
    }
    destroyTextureData(found->second);
    textures_.erase(found);
}

void VulkanGraphBackend::destroyBuffer(const void* token) noexcept {
    auto found = buffers_.find(token);
    if (found == buffers_.end()) {
        return;
    }
    if (context_.device() != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(context_.device());
    }
    if (token != nullptr) {
        auto* buffer = static_cast<Buffer*>(const_cast<void*>(token));
        buffer->setNativeHandle(nullptr);
        buffer->setNativeMemory(nullptr);
        buffer->setMappedData(nullptr);
        buffer->setSizeBytes(0);
    }
    destroyBufferData(found->second);
    buffers_.erase(found);
}

void VulkanGraphBackend::transition(CommandBuffer& command_buffer,
                                    const void* token, bool is_buffer,
                                    GraphResourceUsage from,
                                    GraphResourceUsage to) {
    EscapeHatch escape = command_buffer.escapeHatch();
    auto native = reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
    if (native == VK_NULL_HANDLE) {
        return;
    }

    (void)from;
    const VkPipelineStageFlags destination_stage = stagesFor(to);

    if (is_buffer) {
        auto found = buffers_.find(token);
        if (found == buffers_.end()) {
            return;
        }
        BufferData& data = found->second;
        const GraphResourceUsage effective_from = data.last_usage;
        VkBufferMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
        barrier.srcAccessMask = accessFor(effective_from, false);
        barrier.dstAccessMask = accessFor(to, false);
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.buffer = data.buffer;
        barrier.offset = 0;
        barrier.size = VK_WHOLE_SIZE;
        vkCmdPipelineBarrier(native, stagesFor(effective_from),
                             destination_stage, 0, 0, nullptr, 1, &barrier, 0,
                             nullptr);
        data.last_usage = to;
        return;
    }

    auto found = textures_.find(token);
    if (found == textures_.end()) {
        return;
    }
    TextureData& data = found->second;
    const GraphResourceUsage effective_from = data.last_usage;

    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcAccessMask = accessFor(effective_from, data.depth);
    barrier.dstAccessMask = accessFor(to, data.depth);
    barrier.oldLayout = data.layout;
    barrier.newLayout = layoutFor(to, data.aspect);
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = data.image;
    barrier.subresourceRange.aspectMask = data.aspect;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = VK_REMAINING_MIP_LEVELS;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = VK_REMAINING_ARRAY_LAYERS;

    vkCmdPipelineBarrier(native, stagesFor(effective_from), destination_stage,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);
    data.layout = barrier.newLayout;
    data.last_usage = to;
}

void VulkanGraphBackend::transitionSwapchain(
    CommandBuffer& command_buffer, VkImageLayout new_layout,
    VkAccessFlags src_access, VkPipelineStageFlags src_stage,
    VkPipelineStageFlags dst_stage, VkAccessFlags dst_access) {
    if (swapchain_layouts_.size() != context_.imageCount()) {
        swapchain_layouts_.resize(context_.imageCount(),
                                  VK_IMAGE_LAYOUT_UNDEFINED);
    }
    if (current_image_ >= swapchain_layouts_.size()) {
        return;
    }

    EscapeHatch escape = command_buffer.escapeHatch();
    auto native = reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
    if (native == VK_NULL_HANDLE) {
        return;
    }

    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcAccessMask = src_access;
    barrier.dstAccessMask = dst_access;
    barrier.oldLayout = swapchain_layouts_[current_image_];
    barrier.newLayout = new_layout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = context_.images()[current_image_];
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;

    vkCmdPipelineBarrier(native, src_stage, dst_stage, 0, 0, nullptr, 0,
                         nullptr, 1, &barrier);
    swapchain_layouts_[current_image_] = new_layout;
}

bool VulkanGraphBackend::beginPass(CommandBuffer& command_buffer,
                                   bool swapchain, const void* color,
                                   const void* depth) {
    if (!context_.supportsDynamicRendering() || rendering_active_) {
        return false;
    }
    if (swapchain_layouts_.size() != context_.imageCount()) {
        swapchain_layouts_.resize(context_.imageCount(),
                                  VK_IMAGE_LAYOUT_UNDEFINED);
    }
    if (current_image_ >= context_.imageCount()) {
        return false;
    }

    VkImageView color_view = VK_NULL_HANDLE;
    VkImageLayout color_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    uint32_t width = context_.extent().width;
    uint32_t height = context_.extent().height;

    if (swapchain) {
        transitionSwapchain(command_buffer,
                            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0,
                            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
        color_view = context_.imageViews()[current_image_];
        present_prepared_ = false;
    } else if (color != nullptr) {
        auto found = textures_.find(color);
        if (found != textures_.end()) {
            color_view = found->second.view;
            width = found->second.width;
            height = found->second.height;
            color_layout = found->second.layout;
        }
    }

    VkImageView depth_view = VK_NULL_HANDLE;
    VkImageLayout depth_layout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    VkFormat depth_format = VK_FORMAT_UNDEFINED;
    if (depth != nullptr) {
        auto found = textures_.find(depth);
        if (found != textures_.end()) {
            depth_view = found->second.view;
            depth_layout = found->second.layout;
            depth_format = found->second.format;
        }
    }

    if (color_view == VK_NULL_HANDLE && depth_view == VK_NULL_HANDLE) {
        return false;
    }

    VkRenderingAttachmentInfo color_attachment{};
    color_attachment.sType =
        VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    color_attachment.imageView = color_view;
    color_attachment.imageLayout = color_layout;
    color_attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color_attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color_attachment.clearValue.color = {{0.08f, 0.09f, 0.12f, 1.0f}};

    VkRenderingAttachmentInfo depth_attachment{};
    depth_attachment.sType =
        VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    depth_attachment.imageView = depth_view;
    depth_attachment.imageLayout = depth_layout;
    depth_attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth_attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depth_attachment.clearValue.depthStencil.depth = 1.0f;
    depth_attachment.clearValue.depthStencil.stencil = 0;

    VkRenderingInfo rendering{};
    rendering.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    rendering.renderArea.extent = {width, height};
    rendering.layerCount = 1;
    if (color_view != VK_NULL_HANDLE) {
        rendering.colorAttachmentCount = 1;
        rendering.pColorAttachments = &color_attachment;
    }
    if (depth_view != VK_NULL_HANDLE) {
        rendering.pDepthAttachment = &depth_attachment;
    }

    EscapeHatch escape = command_buffer.escapeHatch();
    auto native = reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
    if (native == VK_NULL_HANDLE) {
        return false;
    }
    context_.cmdBeginRendering()(native, &rendering);
    if (auto* vk_command_buffer =
            dynamic_cast<VulkanCommandBuffer*>(&command_buffer)) {
        vk_command_buffer->setRenderingActive(true);
        vk_command_buffer->setDepthAttachment(depth_view != VK_NULL_HANDLE,
                                              depth_format);
    }

    Viewport viewport{};
    viewport.width = static_cast<float>(width);
    viewport.height = static_cast<float>(height);
    viewport.min_depth = 0.0f;
    viewport.max_depth = 1.0f;
    command_buffer.setViewport(viewport);

    Rect2D scissor{};
    scissor.width = width;
    scissor.height = height;
    command_buffer.setScissor(scissor);

    rendering_active_ = true;
    active_is_swapchain_ = swapchain;
    return true;
}

void VulkanGraphBackend::endPass(CommandBuffer& command_buffer) {
    if (!rendering_active_) {
        return;
    }

    EscapeHatch escape = command_buffer.escapeHatch();
    auto native = reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
    if (native != VK_NULL_HANDLE) {
        context_.cmdEndRendering()(native);
    }
    if (auto* vk_command_buffer =
            dynamic_cast<VulkanCommandBuffer*>(&command_buffer)) {
        vk_command_buffer->setRenderingActive(false);
        vk_command_buffer->setDepthAttachment(false, VK_FORMAT_UNDEFINED);
    }

    rendering_active_ = false;
    if (active_is_swapchain_) {
        transitionSwapchain(
            command_buffer, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
            VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0);
        present_prepared_ = true;
    }
    active_is_swapchain_ = false;
}

void VulkanGraphBackend::preparePresent(CommandBuffer& command_buffer,
                                        uint32_t image_index) {
    if (image_index != current_image_) {
        current_image_ = image_index;
        present_prepared_ = false;
    }
    if (present_prepared_) {
        return;
    }
    if (swapchain_layouts_.size() != context_.imageCount()) {
        swapchain_layouts_.resize(context_.imageCount(),
                                  VK_IMAGE_LAYOUT_UNDEFINED);
    }
    if (current_image_ >= context_.imageCount()) {
        return;
    }

    transitionSwapchain(command_buffer,
                        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_ACCESS_TRANSFER_WRITE_BIT);

    EscapeHatch escape = command_buffer.escapeHatch();
    auto native = reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
    if (native != VK_NULL_HANDLE) {
        VkClearColorValue clear_color{};
        clear_color.float32[0] = 0.08f;
        clear_color.float32[1] = 0.09f;
        clear_color.float32[2] = 0.12f;
        clear_color.float32[3] = 1.0f;
        VkImageSubresourceRange range{};
        range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        range.baseMipLevel = 0;
        range.levelCount = 1;
        range.baseArrayLayer = 0;
        range.layerCount = 1;
        vkCmdClearColorImage(native, context_.images()[current_image_],
                             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                             &clear_color, 1, &range);
    }

    transitionSwapchain(command_buffer, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                        VK_ACCESS_TRANSFER_WRITE_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0);
    present_prepared_ = true;
}

void VulkanGraphBackend::onSwapchainRecreated() {
    swapchain_layouts_.assign(context_.imageCount(),
                              VK_IMAGE_LAYOUT_UNDEFINED);
    current_image_ = 0;
    rendering_active_ = false;
    active_is_swapchain_ = false;
    present_prepared_ = false;

    struct PendingTexture {
        const void* token = nullptr;
        bool        depth = false;
        TextureDesc texture_desc;
        DepthDesc   depth_desc;
    };
    std::vector<PendingTexture> pending;

    for (auto it = textures_.begin(); it != textures_.end();) {
        if (!it->second.follow_swapchain) {
            ++it;
            continue;
        }
        PendingTexture entry;
        entry.token = it->first;
        entry.depth = it->second.depth;
        entry.texture_desc = it->second.texture_desc;
        entry.depth_desc = it->second.depth_desc;
        pending.push_back(entry);
        if (entry.token != nullptr) {
            static_cast<Texture*>(const_cast<void*>(entry.token))
                ->setNativeView(nullptr);
        }
        destroyTextureData(it->second);
        it = textures_.erase(it);
    }

    for (const PendingTexture& entry : pending) {
        const bool created = entry.depth
                                 ? createDepth(entry.token, entry.depth_desc)
                                 : createTexture(entry.token,
                                                 entry.texture_desc);
        if (!created) {
            std::fprintf(stderr,
                         "loom: VulkanGraphBackend: failed to recreate "
                         "swapchain-sized resource after resize\n");
        }
    }
}

void VulkanGraphBackend::setFrameImage(uint32_t image_index) {
    if (image_index != current_image_) {
        current_image_ = image_index;
        present_prepared_ = false;
    }
    if (swapchain_layouts_.size() != context_.imageCount()) {
        swapchain_layouts_.resize(context_.imageCount(),
                                  VK_IMAGE_LAYOUT_UNDEFINED);
    }
}

}  // namespace loom::detail
