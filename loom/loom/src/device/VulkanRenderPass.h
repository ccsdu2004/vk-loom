#pragma once

#include <vulkan/vulkan.h>

#include <span>
#include <vector>

namespace loom::detail {

inline bool hasStencilComponent(VkFormat format) noexcept {
    return format == VK_FORMAT_D24_UNORM_S8_UINT ||
           format == VK_FORMAT_D32_SFLOAT_S8_UINT;
}

// Creates a single-subpass legacy render pass compatible with the graph's
// explicit layout transitions. Color/depth load ops are configurable and
// STORE keeps attachment contents for later reads.
inline VkRenderPass createLegacyRenderPass(
    VkDevice device, VkFormat color_format, VkFormat depth_format,
    bool has_color, bool has_depth,
    std::span<const VkFormat> input_formats = {},
    VkAttachmentLoadOp color_load_op = VK_ATTACHMENT_LOAD_OP_CLEAR,
    VkAttachmentLoadOp depth_load_op = VK_ATTACHMENT_LOAD_OP_CLEAR) {
    std::vector<VkAttachmentDescription> attachments;
    attachments.reserve(2 + input_formats.size());

    uint32_t color_index = 0;
    if (has_color) {
        color_index = static_cast<uint32_t>(attachments.size());
        attachments.push_back({});
        VkAttachmentDescription& color = attachments.back();
        color.format = color_format;
        color.samples = VK_SAMPLE_COUNT_1_BIT;
        color.loadOp = color_load_op;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        color.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        color.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    }

    uint32_t depth_index = 0;
    if (has_depth) {
        const bool stencil = hasStencilComponent(depth_format);
        depth_index = static_cast<uint32_t>(attachments.size());
        attachments.push_back({});
        VkAttachmentDescription& depth = attachments.back();
        depth.format = depth_format;
        depth.samples = VK_SAMPLE_COUNT_1_BIT;
        depth.loadOp = depth_load_op;
        depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depth.stencilLoadOp = stencil ? depth_load_op
                                      : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        depth.stencilStoreOp = stencil ? VK_ATTACHMENT_STORE_OP_STORE
                                       : VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depth.initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        depth.finalLayout = depth.initialLayout;
    }

    VkAttachmentReference color_reference{};
    color_reference.attachment = color_index;
    color_reference.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkAttachmentReference depth_reference{};
    depth_reference.attachment = depth_index;
    depth_reference.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    std::vector<VkAttachmentReference> input_references;
    input_references.reserve(input_formats.size());
    for (VkFormat format : input_formats) {
        const uint32_t index = static_cast<uint32_t>(attachments.size());
        attachments.push_back({});
        VkAttachmentDescription& input = attachments.back();
        input.format = format;
        input.samples = VK_SAMPLE_COUNT_1_BIT;
        input.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        input.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        input.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        input.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        input.initialLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        input.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        VkAttachmentReference reference{};
        reference.attachment = index;
        reference.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        input_references.push_back(reference);
    }

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = has_color ? 1u : 0u;
    subpass.pColorAttachments = has_color ? &color_reference : nullptr;
    subpass.pDepthStencilAttachment = has_depth ? &depth_reference : nullptr;
    subpass.inputAttachmentCount =
        static_cast<uint32_t>(input_references.size());
    subpass.pInputAttachments =
        input_references.empty() ? nullptr : input_references.data();

    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                              VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                              VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT |
                              VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dependency.dstStageMask = dependency.srcStageMask;
    dependency.srcAccessMask = 0;
    dependency.dstAccessMask =
        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
        VK_ACCESS_INPUT_ATTACHMENT_READ_BIT;

    VkRenderPassCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    create_info.attachmentCount =
        static_cast<uint32_t>(attachments.size());
    create_info.pAttachments =
        attachments.empty() ? nullptr : attachments.data();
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
