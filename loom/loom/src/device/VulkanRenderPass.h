#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <span>
#include <vector>

namespace loom::detail {

inline bool hasStencilComponent(VkFormat format) noexcept {
    return format == VK_FORMAT_D24_UNORM_S8_UINT ||
           format == VK_FORMAT_D32_SFLOAT_S8_UINT;
}

inline VkSampleCountFlagBits sampleCountFlag(uint32_t samples) noexcept {
    switch (samples) {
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

// Creates a single-subpass legacy render pass compatible with the graph's
// explicit layout transitions. Color/depth load ops are configurable and STORE
// keeps attachment contents for later reads.
//
// Multisampled color/depth attachments are supported through resolve
// attachments: when a resolve format is supplied and the source is multisampled
// the render pass gains a single-sample resolve attachment (color via
// pResolveAttachments, depth via VkSubpassDescriptionDepthStencilResolve). The
// RenderPass2 API is used so the depth-stencil resolve struct can be chained.
inline VkRenderPass createLegacyRenderPass(
    VkDevice device, VkFormat color_format, VkFormat depth_format,
    bool has_color, bool has_depth,
    std::span<const VkFormat> input_formats = {},
    VkAttachmentLoadOp color_load_op = VK_ATTACHMENT_LOAD_OP_CLEAR,
    VkAttachmentLoadOp depth_load_op = VK_ATTACHMENT_LOAD_OP_CLEAR,
    uint32_t color_samples = 1, uint32_t depth_samples = 1,
    VkFormat color_resolve_format = VK_FORMAT_UNDEFINED,
    VkFormat depth_resolve_format = VK_FORMAT_UNDEFINED,
    VkResolveModeFlagBits depth_resolve_mode = VK_RESOLVE_MODE_NONE) {
    const bool color_resolve = has_color && color_samples > 1 &&
                               color_resolve_format != VK_FORMAT_UNDEFINED;
    const bool depth_resolve =
        has_depth && depth_samples > 1 &&
        depth_resolve_format != VK_FORMAT_UNDEFINED &&
        depth_resolve_mode != VK_RESOLVE_MODE_NONE;

    std::vector<VkAttachmentDescription2> attachments;
    attachments.reserve(4 + input_formats.size());

    uint32_t color_index = 0;
    uint32_t color_resolve_index = 0;
    if (has_color) {
        color_index = static_cast<uint32_t>(attachments.size());
        attachments.push_back({});
        VkAttachmentDescription2& color = attachments.back();
        color.sType = VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2;
        color.format = color_format;
        color.samples = sampleCountFlag(color_samples);
        color.loadOp = color_load_op;
        color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        color.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        color.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

        if (color_resolve) {
            color_resolve_index = static_cast<uint32_t>(attachments.size());
            attachments.push_back({});
            VkAttachmentDescription2& resolve = attachments.back();
            resolve.sType = VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2;
            resolve.format = color_resolve_format;
            resolve.samples = VK_SAMPLE_COUNT_1_BIT;
            resolve.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            resolve.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            resolve.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            resolve.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            resolve.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            resolve.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        }
    }

    uint32_t depth_index = 0;
    uint32_t depth_resolve_index = 0;
    if (has_depth) {
        const bool stencil = hasStencilComponent(depth_format);
        depth_index = static_cast<uint32_t>(attachments.size());
        attachments.push_back({});
        VkAttachmentDescription2& depth = attachments.back();
        depth.sType = VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2;
        depth.format = depth_format;
        depth.samples = sampleCountFlag(depth_samples);
        depth.loadOp = depth_load_op;
        depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depth.stencilLoadOp = stencil ? depth_load_op
                                      : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        depth.stencilStoreOp = stencil ? VK_ATTACHMENT_STORE_OP_STORE
                                       : VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depth.initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        depth.finalLayout = depth.initialLayout;

        if (depth_resolve) {
            const bool resolve_stencil =
                hasStencilComponent(depth_resolve_format);
            depth_resolve_index = static_cast<uint32_t>(attachments.size());
            attachments.push_back({});
            VkAttachmentDescription2& resolve = attachments.back();
            resolve.sType = VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2;
            resolve.format = depth_resolve_format;
            resolve.samples = VK_SAMPLE_COUNT_1_BIT;
            resolve.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            resolve.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            resolve.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            resolve.stencilStoreOp = resolve_stencil
                                         ? VK_ATTACHMENT_STORE_OP_STORE
                                         : VK_ATTACHMENT_STORE_OP_DONT_CARE;
            resolve.initialLayout =
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
            resolve.finalLayout = resolve.initialLayout;
        }
    }

    VkAttachmentReference2 color_reference{};
    color_reference.sType = VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2;
    color_reference.attachment = color_index;
    color_reference.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkAttachmentReference2 color_resolve_reference{};
    color_resolve_reference.sType = VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2;
    color_resolve_reference.attachment = color_resolve_index;
    color_resolve_reference.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkAttachmentReference2 depth_reference{};
    depth_reference.sType = VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2;
    depth_reference.attachment = depth_index;
    depth_reference.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkAttachmentReference2 depth_resolve_reference{};
    depth_resolve_reference.sType = VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2;
    depth_resolve_reference.attachment = depth_resolve_index;
    depth_resolve_reference.layout =
        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    std::vector<VkAttachmentReference2> input_references;
    input_references.reserve(input_formats.size());
    for (VkFormat format : input_formats) {
        const uint32_t index = static_cast<uint32_t>(attachments.size());
        attachments.push_back({});
        VkAttachmentDescription2& input = attachments.back();
        input.sType = VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2;
        input.format = format;
        input.samples = VK_SAMPLE_COUNT_1_BIT;
        input.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        input.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        input.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        input.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        input.initialLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        input.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        VkAttachmentReference2 reference{};
        reference.sType = VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2;
        reference.attachment = index;
        reference.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        reference.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        input_references.push_back(reference);
    }

    VkSubpassDescription2 subpass{};
    subpass.sType = VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_2;
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = has_color ? 1u : 0u;
    subpass.pColorAttachments = has_color ? &color_reference : nullptr;
    subpass.pResolveAttachments =
        color_resolve ? &color_resolve_reference : nullptr;
    subpass.pDepthStencilAttachment = has_depth ? &depth_reference : nullptr;
    subpass.inputAttachmentCount =
        static_cast<uint32_t>(input_references.size());
    subpass.pInputAttachments =
        input_references.empty() ? nullptr : input_references.data();

    VkSubpassDescriptionDepthStencilResolve depth_resolve_info{};
    if (depth_resolve) {
        depth_resolve_info.sType =
            VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_DEPTH_STENCIL_RESOLVE;
        depth_resolve_info.depthResolveMode = depth_resolve_mode;
        depth_resolve_info.stencilResolveMode = VK_RESOLVE_MODE_NONE;
        depth_resolve_info.pDepthStencilResolveAttachment =
            &depth_resolve_reference;
        subpass.pNext = &depth_resolve_info;
    }

    VkSubpassDependency2 dependency{};
    dependency.sType = VK_STRUCTURE_TYPE_SUBPASS_DEPENDENCY_2;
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

    VkRenderPassCreateInfo2 create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO_2;
    create_info.attachmentCount =
        static_cast<uint32_t>(attachments.size());
    create_info.pAttachments =
        attachments.empty() ? nullptr : attachments.data();
    create_info.subpassCount = 1;
    create_info.pSubpasses = &subpass;
    create_info.dependencyCount = 1;
    create_info.pDependencies = &dependency;

    VkRenderPass render_pass = VK_NULL_HANDLE;
    if (vkCreateRenderPass2(device, &create_info, nullptr, &render_pass) !=
        VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }
    return render_pass;
}

}  // namespace loom::detail
