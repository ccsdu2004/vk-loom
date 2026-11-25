#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>

namespace loom::detail {

// Process-wide Vulkan validation warning/error counter.
uint64_t validationIssueCount();
void resetValidationIssueCount();

#ifdef LOOM_VULKAN_VALIDATION_ENABLED
VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity,
    VkDebugUtilsMessageTypeFlagsEXT type,
    const VkDebugUtilsMessengerCallbackDataEXT* data, void* user_data);
#endif

}  // namespace loom::detail
