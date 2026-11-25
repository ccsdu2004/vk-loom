#include "VulkanValidation.h"

#include <atomic>
#include <cstdio>

namespace loom::detail {
namespace {

std::atomic<uint64_t> validation_issue_count{0};

}  // namespace

uint64_t validationIssueCount() {
    return validation_issue_count.load(std::memory_order_relaxed);
}

void resetValidationIssueCount() {
    validation_issue_count.store(0, std::memory_order_relaxed);
}

#ifdef LOOM_VULKAN_VALIDATION_ENABLED
VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity,
    VkDebugUtilsMessageTypeFlagsEXT,
    const VkDebugUtilsMessengerCallbackDataEXT* data, void*) {
    if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
        validation_issue_count.fetch_add(1, std::memory_order_relaxed);
        std::fprintf(stderr, "loom: Vulkan validation: %s\n",
                     data != nullptr && data->pMessage != nullptr
                         ? data->pMessage
                         : "(no message)");
    }
    return VK_FALSE;
}
#endif

}  // namespace loom::detail
