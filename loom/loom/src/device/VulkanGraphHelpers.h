#pragma once

#include "VulkanContext.h"
#include "VulkanGraphBackend.h"

#include <vulkan/vulkan.h>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace loom::detail {

// Pure conversions used by graph resource and pass code. Kept separate from
// VulkanGraphBackend so resource lifetime and pass execution do not also own
// load-op/layout/stage mapping.
class GraphVulkanHelpers final {
public:
    static VkAttachmentLoadOp toVkLoadOp(LoadOp op) noexcept {
        return op == LoadOp::Load ? VK_ATTACHMENT_LOAD_OP_LOAD
                                  : VK_ATTACHMENT_LOAD_OP_CLEAR;
    }

    // Graph resources may be touched by graphics, compute and transfer queues.
    // Declare concurrent sharing across distinct families so cross-queue access
    // is valid without explicit ownership transfers.
    static std::vector<uint32_t> graphQueueFamilies(
        const VulkanContext& context) {
        std::vector<uint32_t> families;
        const auto add = [&families](uint32_t family) {
            if (std::find(families.begin(), families.end(), family) ==
                families.end()) {
                families.push_back(family);
            }
        };
        add(context.graphicsQueueFamily());
        add(context.computeQueueFamily());
        add(context.transferQueueFamily());
        if (families.size() <= 1) {
            return {};
        }
        return families;
    }

    static VkImageLayout layoutFor(GraphResourceUsage usage,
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
            case GraphResourceUsage::ShaderReadWrite:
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

    static VkPipelineStageFlags stagesFor(GraphResourceUsage usage) noexcept {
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
            case GraphResourceUsage::ShaderReadWrite:
                return VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                       VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
            case GraphResourceUsage::TransferSrc:
            case GraphResourceUsage::TransferDst:
                return VK_PIPELINE_STAGE_TRANSFER_BIT;
            case GraphResourceUsage::Present:
                return VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
        }
        return VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    }

    static VkAccessFlags accessFor(GraphResourceUsage usage,
                                   bool depth) noexcept {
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
                return depth
                           ? (VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                              VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT)
                           : (VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
                              VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
            case GraphResourceUsage::ShaderWrite:
                return VK_ACCESS_SHADER_WRITE_BIT;
            case GraphResourceUsage::ShaderReadWrite:
                return VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
            case GraphResourceUsage::TransferSrc:
                return VK_ACCESS_TRANSFER_READ_BIT;
            case GraphResourceUsage::TransferDst:
                return VK_ACCESS_TRANSFER_WRITE_BIT;
        }
        return 0;
    }

    static GraphResourceUsage usageForLayout(VkImageLayout layout) noexcept {
        switch (layout) {
            case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
                return GraphResourceUsage::ColorAttachment;
            case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
            case VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL:
                return GraphResourceUsage::DepthAttachment;
            case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
                return GraphResourceUsage::Sampled;
            case VK_IMAGE_LAYOUT_GENERAL:
                return GraphResourceUsage::ShaderReadWrite;
            case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
                return GraphResourceUsage::TransferSrc;
            case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
                return GraphResourceUsage::TransferDst;
            default:
                return GraphResourceUsage::Undefined;
        }
    }
};

}  // namespace loom::detail
