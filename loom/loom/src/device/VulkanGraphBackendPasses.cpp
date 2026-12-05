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

bool VulkanGraphBackend::beginPass(
    CommandBuffer& command_buffer, bool swapchain, const void* color,
    const void* depth, std::span<const void*> input_attachments,
    LoadOp color_load_op, LoadOp depth_load_op,
    const PassResolveInfo* resolve) {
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
    uint32_t color_sample_count = 1;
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
            color_sample_count = found->second.sample_count;
            width = found->second.width;
            height = found->second.height;
            color_layout = found->second.layout;
        }
    }

    VkImageView depth_view = VK_NULL_HANDLE;
    VkImageLayout depth_layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    VkFormat depth_format = VK_FORMAT_UNDEFINED;
    uint32_t depth_sample_count = 1;
    if (depth != nullptr) {
        auto found = textures_.find(depth);
        if (found != textures_.end()) {
            depth_view = found->second.view;
            depth_layout = found->second.layout;
            depth_format = found->second.format;
            depth_sample_count = found->second.sample_count;
            if (color_view == VK_NULL_HANDLE) {
                width = found->second.width;
                height = found->second.height;
            }
        }
    }

    const bool resolve_swapchain = resolve != nullptr && resolve->swapchain;
    VkImageView resolve_view = VK_NULL_HANDLE;
    VkFormat resolve_format = VK_FORMAT_UNDEFINED;
    VkImageLayout resolve_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkImageView depth_resolve_view = VK_NULL_HANDLE;
    VkFormat depth_resolve_format = VK_FORMAT_UNDEFINED;
    VkImageLayout depth_resolve_layout =
        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    VkResolveModeFlagBits depth_resolve_mode = VK_RESOLVE_MODE_NONE;
    bool has_color_resolve = false;
    bool has_depth_resolve = false;
    if (resolve != nullptr) {
        has_color_resolve = resolve->source != nullptr;
        has_depth_resolve = resolve->depth_source != nullptr;
        if (!has_color_resolve && !has_depth_resolve) {
            return false;
        }
        if (has_color_resolve &&
            (color_view == VK_NULL_HANDLE || color_sample_count <= 1)) {
            return false;
        }
        if (has_depth_resolve &&
            (depth_view == VK_NULL_HANDLE || depth_sample_count <= 1 ||
             resolve->depth_source != depth)) {
            return false;
        }
        if (color_view != VK_NULL_HANDLE && depth_view != VK_NULL_HANDLE &&
            color_sample_count != depth_sample_count) {
            return false;
        }
        if (has_color_resolve) {
            if (resolve_swapchain) {
                transitionSwapchain(
                    command_buffer, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                    0, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                    VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                    VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
                resolve_view = context_.imageViews()[current_image_];
                resolve_format = context_.swapchainFormat();
                resolve_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                present_prepared_ = false;
            } else {
                auto found = textures_.find(resolve->target);
                if (found == textures_.end() ||
                    found->second.view == VK_NULL_HANDLE ||
                    found->second.sample_count != 1) {
                    return false;
                }
                resolve_view = found->second.view;
                resolve_format = found->second.format;
                resolve_layout = found->second.layout;
            }
        }
        if (has_depth_resolve) {
            auto found = textures_.find(resolve->depth_target);
            if (found == textures_.end() ||
                found->second.view == VK_NULL_HANDLE ||
                found->second.sample_count != 1) {
                return false;
            }
            depth_resolve_view = found->second.view;
            depth_resolve_format = found->second.format;
            depth_resolve_layout =
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
            depth_resolve_mode = toVulkanResolveMode(resolve->depth_mode);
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
        if (has_depth_resolve &&
            !context_.supportsDepthResolveMode(depth_resolve_mode)) {
            std::fprintf(stderr,
                         "loom: VulkanGraphBackend: legacy depth resolve mode "
                         "is not supported\n");
            return false;
        }
        const bool has_color = color_view != VK_NULL_HANDLE;
        const bool has_depth = depth_view != VK_NULL_HANDLE;
        const bool color_resolve = has_color_resolve &&
                                   resolve_view != VK_NULL_HANDLE &&
                                   color_sample_count > 1;
        const bool depth_resolve = has_depth_resolve &&
                                   depth_resolve_view != VK_NULL_HANDLE &&
                                   depth_sample_count > 1;
        const VkRenderPass render_pass = getOrCreateRenderPass(
            color_format, depth_format, has_color, has_depth, input_formats,
            GraphVulkanHelpers::toVkLoadOp(color_load_op),
            GraphVulkanHelpers::toVkLoadOp(depth_load_op), color_sample_count,
            depth_sample_count,
            color_resolve ? resolve_format : VK_FORMAT_UNDEFINED,
            depth_resolve ? depth_resolve_format : VK_FORMAT_UNDEFINED,
            depth_resolve ? depth_resolve_mode : VK_RESOLVE_MODE_NONE);
        if (render_pass == VK_NULL_HANDLE) {
            return false;
        }
        const VkFramebuffer framebuffer = getOrCreateFramebuffer(
            render_pass, color_view,
            color_resolve ? resolve_view : VK_NULL_HANDLE, depth_view,
            depth_resolve ? depth_resolve_view : VK_NULL_HANDLE, input_views,
            width, height);
        if (framebuffer == VK_NULL_HANDLE) {
            return false;
        }

        std::vector<VkClearValue> clear_values;
        uint32_t clear_count = 0;
        uint32_t color_attachment_index = 0;
        uint32_t depth_attachment_index = 0;
        if (has_color) {
            color_attachment_index = clear_count++;
            if (color_resolve) {
                ++clear_count;
            }
        }
        if (has_depth) {
            depth_attachment_index = clear_count++;
            if (depth_resolve) {
                ++clear_count;
            }
        }
        clear_count += static_cast<uint32_t>(input_views.size());
        clear_values.resize(clear_count);
        if (has_color) {
            clear_values[color_attachment_index].color =
                {{0.08f, 0.09f, 0.12f, 1.0f}};
        }
        if (has_depth) {
            clear_values[depth_attachment_index].depthStencil.depth = 1.0f;
            clear_values[depth_attachment_index].depthStencil.stencil = 0;
        }

        VkRenderPassBeginInfo begin_info{};
        begin_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        begin_info.renderPass = render_pass;
        begin_info.framebuffer = framebuffer;
        begin_info.renderArea.extent = {width, height};
        begin_info.clearValueCount = clear_count;
        begin_info.pClearValues =
            clear_count > 0 ? clear_values.data() : nullptr;
        vkCmdBeginRenderPass(native, &begin_info, VK_SUBPASS_CONTENTS_INLINE);

        if (auto* vk_command_buffer =
                dynamic_cast<VulkanCommandBuffer*>(&command_buffer)) {
            vk_command_buffer->setRenderingActive(true);
            vk_command_buffer->setDepthAttachment(has_depth, depth_format);
            vk_command_buffer->setColorAttachmentFormat(color_format);
            vk_command_buffer->setColorAttachmentSampleCount(
                color_sample_count);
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
        active_is_swapchain_ = swapchain || resolve_swapchain;
        active_uses_legacy_pass_ = true;
        active_render_pass_ = render_pass;
        return true;
    }

    VkRenderingAttachmentInfo color_attachment{};
    color_attachment.sType =
        VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    color_attachment.imageView = color_view;
    color_attachment.imageLayout = color_layout;
    color_attachment.loadOp = GraphVulkanHelpers::toVkLoadOp(color_load_op);
    color_attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color_attachment.clearValue.color = {{0.08f, 0.09f, 0.12f, 1.0f}};
    if (resolve != nullptr) {
        color_attachment.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
        color_attachment.resolveImageView = resolve_view;
        color_attachment.resolveImageLayout = resolve_layout;
    }

    VkRenderingAttachmentInfo depth_attachment{};
    depth_attachment.sType =
        VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    depth_attachment.imageView = depth_view;
    depth_attachment.imageLayout = depth_layout;
    depth_attachment.loadOp = GraphVulkanHelpers::toVkLoadOp(depth_load_op);
    depth_attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depth_attachment.clearValue.depthStencil.depth = 1.0f;
    depth_attachment.clearValue.depthStencil.stencil = 0;
    if (depth_resolve_view != VK_NULL_HANDLE) {
        depth_attachment.resolveMode = depth_resolve_mode;
        depth_attachment.resolveImageView = depth_resolve_view;
        depth_attachment.resolveImageLayout = depth_resolve_layout;
    }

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
        vk_command_buffer->setColorAttachmentSampleCount(
            color_sample_count);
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
    active_is_swapchain_ = swapchain || resolve_swapchain;
    active_uses_legacy_pass_ = false;
    return true;
}

void VulkanGraphBackend::endPass(CommandBuffer& command_buffer) {
    if (!rendering_active_) {
        return;
    }

    EscapeHatch escape = command_buffer.escapeHatch();
    auto native = reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
    if (native != VK_NULL_HANDLE) {
        if (active_uses_legacy_pass_) {
            vkCmdEndRenderPass(native);
        } else {
            context_.cmdEndRendering()(native);
        }
    }
    if (auto* vk_command_buffer =
            dynamic_cast<VulkanCommandBuffer*>(&command_buffer)) {
        vk_command_buffer->setRenderingActive(false);
        vk_command_buffer->setDepthAttachment(false, VK_FORMAT_UNDEFINED);
        vk_command_buffer->setColorAttachmentFormat(VK_FORMAT_UNDEFINED);
        vk_command_buffer->setActiveRenderPass(VK_NULL_HANDLE, 0);
    }

    multi_subpass_render_pass_ = VK_NULL_HANDLE;
    multi_subpass_framebuffer_ = VK_NULL_HANDLE;
    multi_subpass_index_ = 0;
    multi_subpass_color_formats_.clear();

    active_render_pass_ = VK_NULL_HANDLE;
    rendering_active_ = false;
    active_uses_legacy_pass_ = false;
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

}  // namespace loom::detail
