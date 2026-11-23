#pragma once

#include <loom/Error.h>
#include <loom/policy/PresentPolicy.h>

#include <vulkan/vulkan.h>

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace loom::detail {

// Small Vulkan conversion/error helpers used by VulkanContext. Kept in a
// dedicated unit so context lifecycle code only orchestrates resource creation.
class VulkanContextHelpers final {
public:
    static Error vulkanError(const char* operation, VkResult result) {
        return Error{Error::Code::VulkanCreationFailed,
                     std::string(operation) + " failed (VkResult " +
                         std::to_string(static_cast<int>(result)) + ")"};
    }

    static VkPresentModeKHR toVulkan(PresentMode mode) noexcept {
        switch (mode) {
            case PresentMode::Fifo:
                return VK_PRESENT_MODE_FIFO_KHR;
            case PresentMode::FifoRelaxed:
                return VK_PRESENT_MODE_FIFO_RELAXED_KHR;
            case PresentMode::Mailbox:
                return VK_PRESENT_MODE_MAILBOX_KHR;
            case PresentMode::Immediate:
                return VK_PRESENT_MODE_IMMEDIATE_KHR;
        }
        return VK_PRESENT_MODE_FIFO_KHR;
    }

    static const char* modeName(PresentMode mode) noexcept {
        switch (mode) {
            case PresentMode::Fifo:
                return "Fifo";
            case PresentMode::FifoRelaxed:
                return "FifoRelaxed";
            case PresentMode::Mailbox:
                return "Mailbox";
            case PresentMode::Immediate:
                return "Immediate";
        }
        return "Unknown";
    }

    static bool supportsExtension(
        const std::vector<VkExtensionProperties>& extensions,
        const char* name) {
        for (const VkExtensionProperties& extension : extensions) {
            if (std::strcmp(extension.extensionName, name) == 0) {
                return true;
            }
        }
        return false;
    }

    static bool testFailureEnabled(const char* name) {
        const char* value = std::getenv(name);
        return value != nullptr && value[0] != '\0' && value[0] != '0';
    }
};

}  // namespace loom::detail
