#include "VulkanGraphBackend.h"

#include "VulkanBarriers.h"
#include "VulkanConversions.h"
#include "VulkanGraphHelpers.h"

#include "VulkanCommandBuffer.h"
#include "VulkanContext.h"
#include "VulkanRenderPass.h"

#include <loom/internal/Buffer.h>
#include <loom/internal/Texture.h>

#include <algorithm>
#include <cstdio>

namespace loom::detail {

VulkanGraphBackend::VulkanGraphBackend(VulkanContext& context) noexcept
    : context_(context) {}

VulkanGraphBackend::~VulkanGraphBackend() {
    if (context_.device() != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(context_.device());
    }
    destroyFramebuffers();
    destroyMultiFramebuffers();
    for (auto& [key, render_pass] : multi_render_passes_) {
        (void)key;
        vkDestroyRenderPass(context_.device(), render_pass, nullptr);
    }
    multi_render_passes_.clear();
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

}  // namespace loom::detail
