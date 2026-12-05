#include "VulkanGraphBackend.h"

#include "VulkanBarriers.h"
#include "VulkanCommandBuffer.h"
#include "VulkanContext.h"
#include "VulkanConversions.h"
#include "VulkanGraphHelpers.h"
#include "VulkanRenderPass.h"

#include <loom/internal/Buffer.h>
#include <loom/internal/Texture.h>

#include <algorithm>
#include <cstdio>

namespace loom::detail {

void VulkanGraphBackend::destroyFramebuffers() noexcept {
    if (context_.device() != VK_NULL_HANDLE) {
        for (auto& [key, framebuffer] : framebuffers_) {
            (void)key;
            vkDestroyFramebuffer(context_.device(), framebuffer, nullptr);
        }
    }
    framebuffers_.clear();
}

void VulkanGraphBackend::destroyMultiFramebuffers() noexcept {
    if (context_.device() != VK_NULL_HANDLE) {
        for (auto& [key, framebuffer] : multi_framebuffers_) {
            (void)key;
            vkDestroyFramebuffer(context_.device(), framebuffer, nullptr);
        }
    }
    multi_framebuffers_.clear();
}

VkRenderPass VulkanGraphBackend::getOrCreateRenderPass(
    VkFormat color_format, VkFormat depth_format, bool has_color,
    bool has_depth, const std::vector<VkFormat>& input_formats,
    VkAttachmentLoadOp color_load_op, VkAttachmentLoadOp depth_load_op,
    uint32_t color_samples, uint32_t depth_samples,
    VkFormat color_resolve_format, VkFormat depth_resolve_format,
    VkResolveModeFlagBits depth_resolve_mode) {
    const RenderPassKey key{color_format, depth_format, has_color, has_depth,
                            input_formats, color_load_op, depth_load_op,
                            color_samples, depth_samples, color_resolve_format,
                            depth_resolve_format, depth_resolve_mode};
    auto found = render_passes_.find(key);
    if (found != render_passes_.end()) {
        return found->second;
    }
    const VkRenderPass render_pass = createLegacyRenderPass(
        context_.device(), color_format, depth_format, has_color, has_depth,
        input_formats, color_load_op, depth_load_op, color_samples,
        depth_samples, color_resolve_format, depth_resolve_format,
        depth_resolve_mode);
    if (render_pass != VK_NULL_HANDLE) {
        render_passes_.emplace(key, render_pass);
    }
    return render_pass;
}

VkFramebuffer VulkanGraphBackend::getOrCreateFramebuffer(
    VkRenderPass render_pass, VkImageView color_view,
    VkImageView color_resolve_view, VkImageView depth_view,
    VkImageView depth_resolve_view,
    const std::vector<VkImageView>& input_views, uint32_t width,
    uint32_t height) {
    const FramebufferKey key{color_view, color_resolve_view, depth_view,
                             depth_resolve_view, render_pass, input_views};
    auto found = framebuffers_.find(key);
    if (found != framebuffers_.end()) {
        return found->second;
    }

    std::vector<VkImageView> attachments;
    attachments.reserve(4 + input_views.size());
    if (color_view != VK_NULL_HANDLE) {
        attachments.push_back(color_view);
        if (color_resolve_view != VK_NULL_HANDLE) {
            attachments.push_back(color_resolve_view);
        }
    }
    if (depth_view != VK_NULL_HANDLE) {
        attachments.push_back(depth_view);
        if (depth_resolve_view != VK_NULL_HANDLE) {
            attachments.push_back(depth_resolve_view);
        }
    }
    attachments.insert(attachments.end(), input_views.begin(),
                       input_views.end());

    VkFramebufferCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    create_info.renderPass = render_pass;
    create_info.attachmentCount =
        static_cast<uint32_t>(attachments.size());
    create_info.pAttachments =
        attachments.empty() ? nullptr : attachments.data();
    create_info.width = width;
    create_info.height = height;
    create_info.layers = 1;

    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    if (vkCreateFramebuffer(context_.device(), &create_info, nullptr,
                            &framebuffer) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }
    framebuffers_.emplace(key, framebuffer);
    return framebuffer;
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
    data.sample_count = desc.sample_count == 0 ? 1 : desc.sample_count;
    data.follow_swapchain = desc.width == 0 || desc.height == 0;
    data.texture_desc = desc;

    const uint32_t mip_levels = std::max(desc.mip_levels, 1u);
    const uint32_t array_layers = std::max(desc.array_layers, 1u);
    const VkFormat format = toVulkanFormat(desc.format);
    data.format = format;

    VkImageUsageFlags usage =
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
        VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT |
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
        VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (desc.storage_image) {
        usage |= VK_IMAGE_USAGE_STORAGE_BIT;
    }
    const std::vector<uint32_t> sharing = GraphVulkanHelpers::graphQueueFamilies(context_);
    auto image = context_.createImage(width, height, 1, mip_levels,
                                      array_layers, format, usage, sharing,
                                      toVulkanSampleCount(data.sample_count));
    if (!image) {
        return false;
    }
    data.allocation = *image;

    VkImageViewCreateInfo view_info{};
    view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image = data.allocation.image;
    view_info.viewType = array_layers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY
                                          : VK_IMAGE_VIEW_TYPE_2D;
    view_info.format = format;
    view_info.subresourceRange.aspectMask = data.aspect;
    view_info.subresourceRange.levelCount = mip_levels;
    view_info.subresourceRange.layerCount = array_layers;
    const VkResult result =
        vkCreateImageView(device, &view_info, nullptr, &data.view);
    if (result != VK_SUCCESS) {
        destroyTextureData(data);
        return false;
    }

    if (token != nullptr) {
        auto* texture = static_cast<Texture*>(const_cast<void*>(token));
        texture->setNativeView(reinterpret_cast<void*>(data.view));
        texture->setNativeImage(
            reinterpret_cast<void*>(data.allocation.image));
        texture->setDesc(desc);
        texture->setImageLayout(0);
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
    data.sample_count = desc.sample_count == 0 ? 1 : desc.sample_count;
    data.follow_swapchain = desc.width == 0 || desc.height == 0;
    data.depth_desc = desc;
    const VkFormat format = toVulkanFormat(desc.format);
    data.format = format;
    data.aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
    if (format == VK_FORMAT_D24_UNORM_S8_UINT ||
        format == VK_FORMAT_D32_SFLOAT_S8_UINT) {
        data.aspect |= VK_IMAGE_ASPECT_STENCIL_BIT;
    }

    const std::vector<uint32_t> sharing = GraphVulkanHelpers::graphQueueFamilies(context_);
    auto image = context_.createImage(
        width, height, 1, 1, 1, format,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
            VK_IMAGE_USAGE_SAMPLED_BIT |
            VK_IMAGE_USAGE_TRANSFER_DST_BIT,
        sharing, toVulkanSampleCount(data.sample_count));
    if (!image) {
        return false;
    }
    data.allocation = *image;

    VkImageViewCreateInfo view_info{};
    view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image = data.allocation.image;
    view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view_info.format = format;
    view_info.subresourceRange.aspectMask = data.aspect;
    view_info.subresourceRange.levelCount = 1;
    view_info.subresourceRange.layerCount = 1;
    const VkResult result =
        vkCreateImageView(device, &view_info, nullptr, &data.view);
    if (result != VK_SUCCESS) {
        destroyTextureData(data);
        return false;
    }

    if (token != nullptr) {
        auto* texture = static_cast<Texture*>(const_cast<void*>(token));
        texture->setNativeView(reinterpret_cast<void*>(data.view));
        texture->setImageLayout(0);
    }
    textures_[token] = data;
    return true;
}

bool VulkanGraphBackend::createBuffer(const void* token,
                                      const BufferDesc& desc) {
    if (desc.size_bytes == 0) {
        return false;
    }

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
    requested |= VK_BUFFER_USAGE_TRANSFER_DST_BIT;

    const bool host_visible =
        (requested & (VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                      VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT)) != 0;
    const VkMemoryPropertyFlags properties =
        host_visible
            ? (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
               VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)
            : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;

    const std::vector<uint32_t> sharing = GraphVulkanHelpers::graphQueueFamilies(context_);
    auto allocation =
        context_.createBuffer(desc.size_bytes, requested, properties, sharing);
    if (!allocation && host_visible) {
        allocation = context_.createBuffer(
            desc.size_bytes, requested, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
            sharing);
    }
    if (!allocation) {
        return false;
    }

    BufferData data;
    data.allocation = *allocation;

    if (token != nullptr) {
        auto* buffer = static_cast<Buffer*>(const_cast<void*>(token));
        buffer->setNativeHandle(reinterpret_cast<void*>(data.allocation.buffer));
        buffer->setNativeMemory(reinterpret_cast<void*>(data.allocation.memory));
        buffer->setMappedData(data.allocation.mapped);
        buffer->setSizeBytes(data.allocation.size);
    }

    buffers_[token] = data;
    return true;
}

bool VulkanGraphBackend::importTexture(const void* token) {
    if (token == nullptr) {
        return false;
    }
    auto* texture = static_cast<Texture*>(const_cast<void*>(token));
    if (texture->nativeView() == nullptr ||
        texture->nativeImage() == nullptr) {
        return false;
    }

    const TextureDesc& desc = texture->desc();
    const uint32_t width =
        desc.width == 0 ? context_.extent().width : desc.width;
    const uint32_t height =
        desc.height == 0 ? context_.extent().height : desc.height;
    if (width == 0 || height == 0) {
        return false;
    }

    TextureData data;
    data.imported = true;
    data.allocation.image =
        reinterpret_cast<VkImage>(texture->nativeImage());
    data.view = reinterpret_cast<VkImageView>(texture->nativeView());
    data.layout = static_cast<VkImageLayout>(texture->imageLayout());
    data.last_usage = GraphVulkanHelpers::usageForLayout(data.layout);
    data.aspect = VK_IMAGE_ASPECT_COLOR_BIT;
    data.format = toVulkanFormat(desc.format);
    data.width = width;
    data.height = height;
    data.sample_count = desc.sample_count == 0 ? 1 : desc.sample_count;
    data.texture_desc = desc;
    textures_[token] = data;
    return true;
}

bool VulkanGraphBackend::importBuffer(const void* token) {
    if (token == nullptr) {
        return false;
    }
    auto* buffer = static_cast<Buffer*>(const_cast<void*>(token));
    if (buffer->nativeHandle() == nullptr) {
        return false;
    }

    BufferData data;
    data.imported = true;
    data.allocation.buffer =
        reinterpret_cast<VkBuffer>(buffer->nativeHandle());
    data.allocation.memory =
        reinterpret_cast<VkDeviceMemory>(buffer->nativeMemory());
    data.allocation.mapped = buffer->mappedData();
    data.allocation.size = buffer->sizeBytes();
    buffers_[token] = data;
    return true;
}

void VulkanGraphBackend::destroyTextureData(TextureData& data) noexcept {
    if (data.view != VK_NULL_HANDLE) {
        vkDestroyImageView(context_.device(), data.view, nullptr);
    }
    context_.destroyImage(data.allocation);
    data = {};
}

void VulkanGraphBackend::destroyBufferData(BufferData& data) noexcept {
    context_.destroyBuffer(data.allocation);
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
    destroyFramebuffers();
    destroyMultiFramebuffers();
    if (found->second.imported) {
        textures_.erase(found);
        return;
    }
    if (token != nullptr) {
        auto* texture = static_cast<Texture*>(const_cast<void*>(token));
        texture->setNativeView(nullptr);
        texture->setNativeImage(nullptr);
        texture->setImageLayout(0);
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
    if (found->second.imported) {
        buffers_.erase(found);
        return;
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

}  // namespace loom::detail
