#include "VulkanGraphBackend.h"

#include "VulkanCommandBuffer.h"
#include "VulkanContext.h"
#include "VulkanRenderPass.h"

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
        case GraphResourceUsage::InputAttachment:
            return VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        case GraphResourceUsage::ColorAttachment:
            return VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        case GraphResourceUsage::DepthAttachment:
            if ((aspect & VK_IMAGE_ASPECT_DEPTH_BIT) == 0) {
                return VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            }
            return VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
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
        case GraphResourceUsage::InputAttachment:
            return VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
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
        case GraphResourceUsage::InputAttachment:
            return VK_ACCESS_INPUT_ATTACHMENT_READ_BIT;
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
    destroyFramebuffers();
    if (cached_multi_framebuffer_ != VK_NULL_HANDLE) {
        vkDestroyFramebuffer(context_.device(), cached_multi_framebuffer_,
                             nullptr);
        cached_multi_framebuffer_ = VK_NULL_HANDLE;
    }
    if (cached_multi_render_pass_ != VK_NULL_HANDLE) {
        vkDestroyRenderPass(context_.device(), cached_multi_render_pass_,
                            nullptr);
        cached_multi_render_pass_ = VK_NULL_HANDLE;
    }
    cached_multi_signature_.clear();
    for (const RetiredMultiPass& retired : retired_multi_passes_) {
        if (retired.framebuffer != VK_NULL_HANDLE) {
            vkDestroyFramebuffer(context_.device(), retired.framebuffer,
                                 nullptr);
        }
        if (retired.render_pass != VK_NULL_HANDLE) {
            vkDestroyRenderPass(context_.device(), retired.render_pass,
                                nullptr);
        }
    }
    retired_multi_passes_.clear();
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

    for (auto& [key, render_pass] : render_passes_) {
        (void)key;
        vkDestroyRenderPass(context_.device(), render_pass, nullptr);
    }
    render_passes_.clear();
}

void VulkanGraphBackend::destroyFramebuffers() noexcept {
    if (context_.device() != VK_NULL_HANDLE) {
        for (auto& [key, framebuffer] : framebuffers_) {
            (void)key;
            vkDestroyFramebuffer(context_.device(), framebuffer, nullptr);
        }
    }
    framebuffers_.clear();
}

VkRenderPass VulkanGraphBackend::getOrCreateRenderPass(
    VkFormat color_format, VkFormat depth_format, bool has_color,
    bool has_depth, const std::vector<VkFormat>& input_formats) {
    const RenderPassKey key{color_format, depth_format, has_color, has_depth,
                            input_formats};
    auto found = render_passes_.find(key);
    if (found != render_passes_.end()) {
        return found->second;
    }
    const VkRenderPass render_pass = createLegacyRenderPass(
        context_.device(), color_format, depth_format, has_color, has_depth,
        input_formats);
    if (render_pass != VK_NULL_HANDLE) {
        render_passes_.emplace(key, render_pass);
    }
    return render_pass;
}

VkFramebuffer VulkanGraphBackend::getOrCreateFramebuffer(
    VkRenderPass render_pass, VkImageView color_view, VkImageView depth_view,
    const std::vector<VkImageView>& input_views, uint32_t width,
    uint32_t height) {
    const FramebufferKey key{color_view, depth_view, render_pass,
                             input_views};
    auto found = framebuffers_.find(key);
    if (found != framebuffers_.end()) {
        return found->second;
    }

    std::vector<VkImageView> attachments;
    attachments.reserve(2 + input_views.size());
    if (color_view != VK_NULL_HANDLE) {
        attachments.push_back(color_view);
    }
    if (depth_view != VK_NULL_HANDLE) {
        attachments.push_back(depth_view);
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

    const uint32_t mip_levels = std::max(desc.mip_levels, 1u);
    const uint32_t array_layers = std::max(desc.array_layers, 1u);
    const VkFormat format = toVulkanFormat(desc.format);
    data.format = format;

    auto image = context_.createImage(
        width, height, 1, mip_levels, array_layers, format,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
            VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT |
            VK_IMAGE_USAGE_SAMPLED_BIT |
            VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
            VK_IMAGE_USAGE_TRANSFER_DST_BIT);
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

    auto image = context_.createImage(
        width, height, 1, 1, 1, format,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
            VK_IMAGE_USAGE_SAMPLED_BIT |
            VK_IMAGE_USAGE_TRANSFER_DST_BIT);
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
        static_cast<Texture*>(const_cast<void*>(token))
            ->setNativeView(reinterpret_cast<void*>(data.view));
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

    auto allocation =
        context_.createBuffer(desc.size_bytes, requested, properties);
    if (!allocation && host_visible) {
        allocation = context_.createBuffer(
            desc.size_bytes, requested, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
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
    if (token != nullptr) {
        auto* texture = static_cast<Texture*>(const_cast<void*>(token));
        texture->setNativeView(nullptr);
        texture->setNativeImage(nullptr);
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

    // `from` is the graph-plan value for this compile. The backend keeps its
    // own cross-frame state because the plan restarts from Undefined each time.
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
        barrier.buffer = data.allocation.buffer;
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
    barrier.image = data.allocation.image;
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

bool VulkanGraphBackend::beginPass(
    CommandBuffer& command_buffer, bool swapchain, const void* color,
    const void* depth, std::span<const void*> input_attachments) {
    if (rendering_active_) {
        return false;
    }
    if (swapchain_layouts_.size() != context_.imageCount()) {
        swapchain_layouts_.resize(context_.imageCount(),
                                  VK_IMAGE_LAYOUT_UNDEFINED);
    }
    if (swapchain && current_image_ >= context_.imageCount()) {
        return false;
    }

    VkImageView color_view = VK_NULL_HANDLE;
    VkImageLayout color_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkFormat color_format = VK_FORMAT_UNDEFINED;
    uint32_t width = context_.extent().width;
    uint32_t height = context_.extent().height;

    if (swapchain) {
        transitionSwapchain(command_buffer,
                            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0,
                            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
        color_view = context_.imageViews()[current_image_];
        color_format = context_.swapchainFormat();
        present_prepared_ = false;
    } else if (color != nullptr) {
        auto found = textures_.find(color);
        if (found != textures_.end()) {
            color_view = found->second.view;
            color_format = found->second.format;
            width = found->second.width;
            height = found->second.height;
            color_layout = found->second.layout;
        }
    }

    VkImageView depth_view = VK_NULL_HANDLE;
    VkImageLayout depth_layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    VkFormat depth_format = VK_FORMAT_UNDEFINED;
    if (depth != nullptr) {
        auto found = textures_.find(depth);
        if (found != textures_.end()) {
            depth_view = found->second.view;
            depth_layout = found->second.layout;
            depth_format = found->second.format;
            if (color_view == VK_NULL_HANDLE) {
                width = found->second.width;
                height = found->second.height;
            }
        }
    }

    std::vector<VkImageView> input_views;
    std::vector<VkFormat> input_formats;
    input_views.reserve(input_attachments.size());
    input_formats.reserve(input_attachments.size());
    for (const void* token : input_attachments) {
        auto found = textures_.find(token);
        if (found == textures_.end() ||
            found->second.view == VK_NULL_HANDLE) {
            return false;
        }
        input_views.push_back(found->second.view);
        input_formats.push_back(found->second.format);
        if (color_view == VK_NULL_HANDLE && depth_view == VK_NULL_HANDLE) {
            width = found->second.width;
            height = found->second.height;
        }
    }

    if (color_view == VK_NULL_HANDLE && depth_view == VK_NULL_HANDLE) {
        return false;
    }

    EscapeHatch escape = command_buffer.escapeHatch();
    auto native = reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
    if (native == VK_NULL_HANDLE) {
        return false;
    }

    if (!context_.supportsDynamicRendering()) {
        const bool has_color = color_view != VK_NULL_HANDLE;
        const bool has_depth = depth_view != VK_NULL_HANDLE;
        const VkRenderPass render_pass = getOrCreateRenderPass(
            color_format, depth_format, has_color, has_depth,
            input_formats);
        if (render_pass == VK_NULL_HANDLE) {
            return false;
        }
        const VkFramebuffer framebuffer = getOrCreateFramebuffer(
            render_pass, color_view, depth_view, input_views, width, height);
        if (framebuffer == VK_NULL_HANDLE) {
            return false;
        }

        VkClearValue clear_values[2]{};
        uint32_t clear_count = 0;
        if (has_color) {
            clear_values[clear_count].color = {{0.08f, 0.09f, 0.12f, 1.0f}};
            ++clear_count;
        }
        if (has_depth) {
            clear_values[clear_count].depthStencil.depth = 1.0f;
            clear_values[clear_count].depthStencil.stencil = 0;
            ++clear_count;
        }

        VkRenderPassBeginInfo begin_info{};
        begin_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        begin_info.renderPass = render_pass;
        begin_info.framebuffer = framebuffer;
        begin_info.renderArea.extent = {width, height};
        begin_info.clearValueCount = clear_count;
        begin_info.pClearValues =
            clear_count > 0 ? clear_values : nullptr;
        vkCmdBeginRenderPass(native, &begin_info, VK_SUBPASS_CONTENTS_INLINE);

        if (auto* vk_command_buffer =
                dynamic_cast<VulkanCommandBuffer*>(&command_buffer)) {
            vk_command_buffer->setRenderingActive(true);
            vk_command_buffer->setDepthAttachment(has_depth, depth_format);
            vk_command_buffer->setColorAttachmentFormat(color_format);
            vk_command_buffer->setActiveRenderPass(render_pass, 0);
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
        active_render_pass_ = render_pass;
        return true;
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

    context_.cmdBeginRendering()(native, &rendering);
    if (auto* vk_command_buffer =
            dynamic_cast<VulkanCommandBuffer*>(&command_buffer)) {
        vk_command_buffer->setRenderingActive(true);
        vk_command_buffer->setDepthAttachment(depth_view != VK_NULL_HANDLE,
                                              depth_format);
        vk_command_buffer->setColorAttachmentFormat(color_format);
        vk_command_buffer->setActiveRenderPass(VK_NULL_HANDLE, 0);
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

bool VulkanGraphBackend::beginMultiPass(
    CommandBuffer& command_buffer, std::span<const SubpassBeginInfo> subpasses,
    const void* depth_token) {
    if (rendering_active_ || subpasses.empty()) {
        return false;
    }
    if (swapchain_layouts_.size() != context_.imageCount()) {
        swapchain_layouts_.resize(context_.imageCount(),
                                  VK_IMAGE_LAYOUT_UNDEFINED);
    }
    if (current_image_ >= context_.imageCount()) {
        return false;
    }

    EscapeHatch escape = command_buffer.escapeHatch();
    auto native = reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
    if (native == VK_NULL_HANDLE) {
        return false;
    }

    struct ColorAttachment {
        const void*   token = nullptr;
        bool          swapchain = false;
        VkImageView   view = VK_NULL_HANDLE;
        VkFormat      format = VK_FORMAT_UNDEFINED;
    };
    std::vector<ColorAttachment> color_attachments;
    std::unordered_map<const void*, uint32_t> color_indices;
    uint32_t swapchain_index = ~0u;
    bool swapchain_transitioned = false;

    auto resolve_color = [&](const SubpassBeginInfo& info) -> uint32_t {
        if (info.swapchain) {
            if (swapchain_index == ~0u) {
                if (!swapchain_transitioned) {
                    transitionSwapchain(
                        command_buffer,
                        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0,
                        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
                    swapchain_transitioned = true;
                }
                ColorAttachment attachment;
                attachment.swapchain = true;
                attachment.view = context_.imageViews()[current_image_];
                attachment.format = context_.swapchainFormat();
                swapchain_index =
                    static_cast<uint32_t>(color_attachments.size());
                color_attachments.push_back(attachment);
            }
            return swapchain_index;
        }
        if (info.color == nullptr) {
            return ~0u;
        }
        auto existing = color_indices.find(info.color);
        if (existing != color_indices.end()) {
            return existing->second;
        }
        auto found = textures_.find(info.color);
        if (found == textures_.end()) {
            return ~0u;
        }
        ColorAttachment attachment;
        attachment.token = info.color;
        attachment.view = found->second.view;
        attachment.format = found->second.format;
        const uint32_t index =
            static_cast<uint32_t>(color_attachments.size());
        color_attachments.push_back(attachment);
        color_indices[info.color] = index;
        return index;
    };

    std::vector<std::vector<uint32_t>> subpass_colors;
    subpass_colors.reserve(subpasses.size());
    for (const SubpassBeginInfo& info : subpasses) {
        const uint32_t index = resolve_color(info);
        if (index == ~0u && !info.swapchain && info.color == nullptr) {
            return false;
        }
        subpass_colors.push_back({index});
    }
    if (color_attachments.empty() && depth_token == nullptr) {
        return false;
    }

    uint32_t width = context_.extent().width;
    uint32_t height = context_.extent().height;
    VkFormat depth_format = VK_FORMAT_UNDEFINED;
    VkImageView depth_view = VK_NULL_HANDLE;
    if (depth_token != nullptr) {
        auto found = textures_.find(depth_token);
        if (found == textures_.end()) {
            return false;
        }
        depth_view = found->second.view;
        depth_format = found->second.format;
        width = found->second.width;
        height = found->second.height;
    }
    for (const ColorAttachment& attachment : color_attachments) {
        if (attachment.token != nullptr) {
            auto found = textures_.find(attachment.token);
            if (found != textures_.end()) {
                width = found->second.width;
                height = found->second.height;
                break;
            }
        }
    }

    struct ExternalInput {
        const void* token = nullptr;
        VkImageView view = VK_NULL_HANDLE;
        VkFormat    format = VK_FORMAT_UNDEFINED;
    };
    std::vector<ExternalInput> external_inputs;
    std::unordered_map<const void*, uint32_t> external_indices;
    const uint32_t first_external_index =
        static_cast<uint32_t>(color_attachments.size()) +
        (depth_view != VK_NULL_HANDLE ? 1u : 0u);

    std::vector<std::vector<uint32_t>> subpass_inputs;
    subpass_inputs.reserve(subpasses.size());
    for (const SubpassBeginInfo& info : subpasses) {
        std::vector<uint32_t> inputs;
        inputs.reserve(info.inputs.size());
        for (const void* token : info.inputs) {
            auto color = color_indices.find(token);
            if (color != color_indices.end()) {
                inputs.push_back(color->second);
                continue;
            }
            auto existing = external_indices.find(token);
            if (existing != external_indices.end()) {
                inputs.push_back(existing->second);
                continue;
            }
            auto found = textures_.find(token);
            if (found == textures_.end()) {
                return false;
            }
            const uint32_t index =
                first_external_index +
                static_cast<uint32_t>(external_inputs.size());
            ExternalInput input;
            input.token = token;
            input.view = found->second.view;
            input.format = found->second.format;
            external_inputs.push_back(input);
            external_indices[token] = index;
            inputs.push_back(index);
        }
        subpass_inputs.push_back(std::move(inputs));
    }

    std::vector<VkAttachmentDescription> attachments;
    attachments.reserve(color_attachments.size() +
                        (depth_view != VK_NULL_HANDLE ? 1u : 0u) +
                        external_inputs.size());
    for (const ColorAttachment& color : color_attachments) {
        VkAttachmentDescription attachment{};
        attachment.format = color.format;
        attachment.samples = VK_SAMPLE_COUNT_1_BIT;
        attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        attachment.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        attachments.push_back(attachment);
    }
    if (depth_view != VK_NULL_HANDLE) {
        const bool stencil = hasStencilComponent(depth_format);
        VkAttachmentDescription attachment{};
        attachment.format = depth_format;
        attachment.samples = VK_SAMPLE_COUNT_1_BIT;
        attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachment.stencilLoadOp =
            stencil ? VK_ATTACHMENT_LOAD_OP_CLEAR
                    : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.stencilStoreOp =
            stencil ? VK_ATTACHMENT_STORE_OP_STORE
                    : VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.initialLayout =
            VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        attachment.finalLayout = attachment.initialLayout;
        attachments.push_back(attachment);
    }
    for (const ExternalInput& input : external_inputs) {
        VkAttachmentDescription attachment{};
        attachment.format = input.format;
        attachment.samples = VK_SAMPLE_COUNT_1_BIT;
        attachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        attachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.initialLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        attachment.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        attachments.push_back(attachment);
    }

    // Attachment order is color -> depth -> external inputs.
    const uint32_t depth_index =
        static_cast<uint32_t>(color_attachments.size());
    std::vector<std::vector<VkAttachmentReference>> color_refs;
    std::vector<std::vector<VkAttachmentReference>> input_refs;
    color_refs.reserve(subpasses.size());
    input_refs.reserve(subpasses.size());
    VkAttachmentReference depth_reference{};
    if (depth_view != VK_NULL_HANDLE) {
        depth_reference.attachment = depth_index;
        depth_reference.layout =
            VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    }
    std::vector<VkSubpassDescription> descriptions;
    descriptions.reserve(subpasses.size());
    for (size_t index = 0; index < subpasses.size(); ++index) {
        std::vector<VkAttachmentReference> colors;
        colors.reserve(subpass_colors[index].size());
        for (uint32_t attachment : subpass_colors[index]) {
            if (attachment == ~0u) {
                continue;
            }
            VkAttachmentReference reference{};
            reference.attachment = attachment;
            reference.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            colors.push_back(reference);
        }
        std::vector<VkAttachmentReference> inputs;
        inputs.reserve(subpass_inputs[index].size());
        for (uint32_t attachment : subpass_inputs[index]) {
            VkAttachmentReference reference{};
            reference.attachment = attachment;
            reference.layout =
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            inputs.push_back(reference);
        }
        color_refs.push_back(std::move(colors));
        input_refs.push_back(std::move(inputs));

        VkSubpassDescription description{};
        description.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        description.colorAttachmentCount =
            static_cast<uint32_t>(color_refs.back().size());
        description.pColorAttachments =
            color_refs.back().empty() ? nullptr : color_refs.back().data();
        description.inputAttachmentCount =
            static_cast<uint32_t>(input_refs.back().size());
        description.pInputAttachments =
            input_refs.back().empty() ? nullptr : input_refs.back().data();
        if (depth_view != VK_NULL_HANDLE) {
            description.pDepthStencilAttachment = &depth_reference;
        }
        descriptions.push_back(description);
    }

    std::vector<VkSubpassDependency> dependencies;
    VkSubpassDependency external{};
    external.srcSubpass = VK_SUBPASS_EXTERNAL;
    external.dstSubpass = 0;
    external.srcStageMask = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    external.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                            VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                            VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    external.srcAccessMask = 0;
    external.dstAccessMask =
        VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
        VK_ACCESS_INPUT_ATTACHMENT_READ_BIT |
        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies.push_back(external);
    for (uint32_t index = 0; index + 1 < subpasses.size(); ++index) {
        VkSubpassDependency dependency{};
        dependency.srcSubpass = index;
        dependency.dstSubpass = index + 1;
        dependency.srcStageMask =
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
            VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
            VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        dependency.dstStageMask =
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
            VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
            VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        dependency.srcAccessMask =
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        dependency.dstAccessMask =
            VK_ACCESS_INPUT_ATTACHMENT_READ_BIT |
            VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        dependencies.push_back(dependency);
    }

    std::vector<const void*> signature;
    signature.reserve(subpasses.size() * 4 + 1);
    for (const SubpassBeginInfo& info : subpasses) {
        signature.push_back(
            info.swapchain ? reinterpret_cast<const void*>(uintptr_t{1})
                           : nullptr);
        signature.push_back(info.color);
        for (const void* input : info.inputs) {
            signature.push_back(input);
        }
    }
    signature.push_back(depth_token);

    VkRenderPass render_pass = cached_multi_render_pass_;
    const bool reuse = render_pass != VK_NULL_HANDLE &&
                       cached_multi_signature_ == signature;
    if (!reuse) {
        if (cached_multi_render_pass_ != VK_NULL_HANDLE) {
            vkDeviceWaitIdle(context_.device());
            for (const RetiredMultiPass& retired :
                 retired_multi_passes_) {
                if (retired.framebuffer != VK_NULL_HANDLE) {
                    vkDestroyFramebuffer(context_.device(),
                                         retired.framebuffer, nullptr);
                }
            }
            retired_multi_passes_.clear();
            vkDestroyRenderPass(context_.device(),
                                cached_multi_render_pass_, nullptr);
            cached_multi_render_pass_ = VK_NULL_HANDLE;
            cached_multi_signature_.clear();
        }

        VkRenderPassCreateInfo pass_info{};
        pass_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        pass_info.attachmentCount =
            static_cast<uint32_t>(attachments.size());
        pass_info.pAttachments =
            attachments.empty() ? nullptr : attachments.data();
        pass_info.subpassCount =
            static_cast<uint32_t>(descriptions.size());
        pass_info.pSubpasses = descriptions.data();
        pass_info.dependencyCount =
            static_cast<uint32_t>(dependencies.size());
        pass_info.pDependencies = dependencies.data();

        render_pass = VK_NULL_HANDLE;
        if (vkCreateRenderPass(context_.device(), &pass_info, nullptr,
                               &render_pass) != VK_SUCCESS) {
            return false;
        }
        cached_multi_render_pass_ = render_pass;
        cached_multi_signature_ = signature;
    }

    std::vector<VkImageView> framebuffer_attachments;
    framebuffer_attachments.reserve(attachments.size());
    for (const ColorAttachment& color : color_attachments) {
        framebuffer_attachments.push_back(color.view);
    }
    if (depth_view != VK_NULL_HANDLE) {
        framebuffer_attachments.push_back(depth_view);
    }
    for (const ExternalInput& input : external_inputs) {
        framebuffer_attachments.push_back(input.view);
    }

    VkFramebufferCreateInfo framebuffer_info{};
    framebuffer_info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    framebuffer_info.renderPass = render_pass;
    framebuffer_info.attachmentCount =
        static_cast<uint32_t>(framebuffer_attachments.size());
    framebuffer_info.pAttachments = framebuffer_attachments.data();
    framebuffer_info.width = width;
    framebuffer_info.height = height;
    framebuffer_info.layers = 1;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    if (vkCreateFramebuffer(context_.device(), &framebuffer_info, nullptr,
                            &framebuffer) != VK_SUCCESS) {
        return false;
    }

    std::vector<VkClearValue> clear_values(attachments.size());
    for (size_t index = 0; index < color_attachments.size(); ++index) {
        clear_values[index].color = {{0.08f, 0.09f, 0.12f, 1.0f}};
    }
    if (depth_view != VK_NULL_HANDLE) {
        clear_values[depth_index].depthStencil.depth = 1.0f;
        clear_values[depth_index].depthStencil.stencil = 0;
    }

    VkRenderPassBeginInfo begin_info{};
    begin_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    begin_info.renderPass = render_pass;
    begin_info.framebuffer = framebuffer;
    begin_info.renderArea.extent = {width, height};
    begin_info.clearValueCount =
        static_cast<uint32_t>(clear_values.size());
    begin_info.pClearValues = clear_values.data();
    vkCmdBeginRenderPass(native, &begin_info, VK_SUBPASS_CONTENTS_INLINE);

    bool has_swapchain = false;
    VkFormat first_format = VK_FORMAT_UNDEFINED;
    for (const ColorAttachment& color : color_attachments) {
        has_swapchain = has_swapchain || color.swapchain;
        if (first_format == VK_FORMAT_UNDEFINED) {
            first_format = color.format;
        }
    }

    if (auto* vk_command_buffer =
            dynamic_cast<VulkanCommandBuffer*>(&command_buffer)) {
        vk_command_buffer->setRenderingActive(true);
        vk_command_buffer->setDepthAttachment(depth_view != VK_NULL_HANDLE,
                                              depth_format);
        vk_command_buffer->setColorAttachmentFormat(first_format);
        vk_command_buffer->setActiveRenderPass(render_pass, 0);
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
    active_is_swapchain_ = has_swapchain;
    active_render_pass_ = render_pass;
    multi_subpass_render_pass_ = render_pass;
    multi_subpass_framebuffer_ = framebuffer;
    multi_subpass_index_ = 0;
    return true;
}

void VulkanGraphBackend::nextSubpass(CommandBuffer& command_buffer) {
    if (!rendering_active_ || multi_subpass_render_pass_ == VK_NULL_HANDLE) {
        return;
    }
    EscapeHatch escape = command_buffer.escapeHatch();
    auto native = reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
    if (native == VK_NULL_HANDLE) {
        return;
    }
    vkCmdNextSubpass(native, VK_SUBPASS_CONTENTS_INLINE);
    ++multi_subpass_index_;
    if (auto* vk_command_buffer =
            dynamic_cast<VulkanCommandBuffer*>(&command_buffer)) {
        vk_command_buffer->setActiveRenderPass(multi_subpass_render_pass_,
                                               multi_subpass_index_);
    }
}

void VulkanGraphBackend::endPass(CommandBuffer& command_buffer) {
    if (!rendering_active_) {
        return;
    }

    EscapeHatch escape = command_buffer.escapeHatch();
    auto native = reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
    if (native != VK_NULL_HANDLE) {
        if (context_.supportsDynamicRendering()) {
            context_.cmdEndRendering()(native);
        } else {
            vkCmdEndRenderPass(native);
        }
    }
    if (auto* vk_command_buffer =
            dynamic_cast<VulkanCommandBuffer*>(&command_buffer)) {
        vk_command_buffer->setRenderingActive(false);
        vk_command_buffer->setDepthAttachment(false, VK_FORMAT_UNDEFINED);
        vk_command_buffer->setColorAttachmentFormat(VK_FORMAT_UNDEFINED);
        vk_command_buffer->setActiveRenderPass(VK_NULL_HANDLE, 0);
    }

    if (multi_subpass_framebuffer_ != VK_NULL_HANDLE) {
        retired_multi_passes_.push_back(
            {VK_NULL_HANDLE, multi_subpass_framebuffer_, frame_counter_});
    }
    multi_subpass_render_pass_ = VK_NULL_HANDLE;
    multi_subpass_framebuffer_ = VK_NULL_HANDLE;
    multi_subpass_index_ = 0;

    active_render_pass_ = VK_NULL_HANDLE;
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
    destroyFramebuffers();
    if (cached_multi_framebuffer_ != VK_NULL_HANDLE) {
        vkDestroyFramebuffer(context_.device(), cached_multi_framebuffer_,
                             nullptr);
        cached_multi_framebuffer_ = VK_NULL_HANDLE;
    }
    if (cached_multi_render_pass_ != VK_NULL_HANDLE) {
        vkDestroyRenderPass(context_.device(), cached_multi_render_pass_,
                            nullptr);
        cached_multi_render_pass_ = VK_NULL_HANDLE;
    }
    cached_multi_signature_.clear();
    for (const RetiredMultiPass& retired : retired_multi_passes_) {
        if (retired.framebuffer != VK_NULL_HANDLE) {
            vkDestroyFramebuffer(context_.device(), retired.framebuffer,
                                 nullptr);
        }
        if (retired.render_pass != VK_NULL_HANDLE) {
            vkDestroyRenderPass(context_.device(), retired.render_pass,
                                nullptr);
        }
    }
    retired_multi_passes_.clear();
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
    ++frame_counter_;
    for (auto it = retired_multi_passes_.begin();
         it != retired_multi_passes_.end();) {
        if (it->frame + 2 <= frame_counter_) {
            if (it->framebuffer != VK_NULL_HANDLE) {
                vkDestroyFramebuffer(context_.device(), it->framebuffer,
                                     nullptr);
            }
            if (it->render_pass != VK_NULL_HANDLE) {
                vkDestroyRenderPass(context_.device(), it->render_pass,
                                    nullptr);
            }
            it = retired_multi_passes_.erase(it);
        } else {
            ++it;
        }
    }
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
