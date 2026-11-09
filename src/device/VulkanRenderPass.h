#pragma once

#include <vulkan/vulkan.h>

namespace loom::detail {

inline bool hasStencilComponent(VkFormat format) noexcept {
    return format == VK_FORMAT_D24_UNORM_S8_UINT ||
           format == VK_FORMAT_D32_SFLOAT_S8_UINT;
}

// Creates a single-subpass legacy render pass compatible with the graph's
// explicit layout transitions. Color/depth use CLEAR load + STORE store and
// remain in attachment layouts at the end of the pass.
inline VkRenderPass createLegacyRenderPass(VkDevice device,
                                           VkFormat color_format,
                                           VkFormat depth_format,
                                           bool has_color,
                                           bool has_depth) {
    VkAttachmentDescription attachments[2]{};
    uint32_t attachment_count = 0;

    uint32_t color_index = 0;
    if (has_color) {
        VkAttachmentDescription& color = attachments[attachment_count];
        color.format = color_format;
        color.samples = VK_SAMPLE_COUNT_1_BIT;
        color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        color.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        color.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        color_index = attachment_count++;
    }

    uint32_t depth_index = 0;
    if (has_depth) {
        const bool stencil = hasStencilComponent(depth_format);
        VkAttachmentDescription& depth = attachments[attachment_count];
        depth.format = depth_format;
        depth.samples = VK_SAMPLE_COUNT_1_BIT;
        depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depth.stencilLoadOp = stencil ? VK_ATTACHMENT_LOAD_OP_CLEAR
                                      : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        depth.stencilStoreOp = stencil ? VK_ATTACHMENT_STORE_OP_STORE
                                       : VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depth.initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        depth.finalLayout = depth.initialLayout;
        depth_index = attachment_count++;
    }

    VkAttachmentReference color_reference{};
    color_reference.attachment = color_index;
    color_reference.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkAttachmentReference depth_reference{};
    depth_reference.attachment = depth_index;
    depth_reference.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = has_color ? 1u : 0u;
    subpass.pColorAttachments = has_color ? &color_reference : nullptr;
    subpass.pDepthStencilAttachment = has_depth ? &depth_reference : nullptr;

    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                              VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                              VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependency.dstStageMask = dependency.srcStageMask;
    dependency.srcAccessMask = 0;
    dependency.dstAccessMask =
        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    create_info.attachmentCount = attachment_count;
    create_info.pAttachments = attachments;
    create_info.subpassCount = 1;
    create_info.pSubpasses = &subpass;
    create_info.dependencyCount = 1;
    create_info.pDependencies = &dependency;

    VkRenderPass render_pass = VK_NULL_HANDLE;
    if (vkCreateRenderPass(device, &create_info, nullptr, &render_pass) !=
        VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }
    return render_pass;
}

}  // namespace loom::detail
