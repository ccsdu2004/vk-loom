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
#include <unordered_map>
#include <vector>

namespace loom::detail {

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
    // Framebuffers reference swapchain image views and must be rebuilt. The
    // format-based multi-subpass render passes remain valid.
    if (context_.device() != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(context_.device());
    }
    destroyFramebuffers();
    destroyMultiFramebuffers();
    swapchain_layouts_.assign(context_.imageCount(),
                              VK_IMAGE_LAYOUT_UNDEFINED);
    current_image_ = 0;
    rendering_active_ = false;
    active_is_swapchain_ = false;
    active_uses_legacy_pass_ = false;
    present_prepared_ = false;
    multi_subpass_color_formats_.clear();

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
