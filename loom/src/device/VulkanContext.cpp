#define GLFW_INCLUDE_NONE
#include "VulkanContext.h"

#include "VulkanBarriers.h"
#include "VulkanContextHelpers.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <limits>
#include <string>
#include <utility>

namespace loom::detail {
namespace {

std::atomic<uint64_t> validation_issue_count{0};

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

}  // namespace

uint64_t validationIssueCount() {
    return validation_issue_count.load(std::memory_order_relaxed);
}

void resetValidationIssueCount() {
    validation_issue_count.store(0, std::memory_order_relaxed);
}

Expected<std::unique_ptr<VulkanContext>, Error> VulkanContext::create(
    void* native_window, uint32_t width, uint32_t height,
    const PresentPolicy* present_policy, bool force_legacy_render_pass) {
    if (native_window == nullptr || width == 0 || height == 0) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::create: invalid window or extent"};
    }

    std::unique_ptr<VulkanContext> context(new VulkanContext());
    context->setPresentPolicy(present_policy);
    context->width_ = width;
    context->height_ = height;
    context->prefer_legacy_render_pass_ = force_legacy_render_pass;

    if (auto result = context->createInstance(); !result) {
        return result.error();
    }
    if (auto result = context->createSurface(native_window); !result) {
        return result.error();
    }
    if (auto result = context->pickPhysicalDevice(); !result) {
        return result.error();
    }
    if (auto result = context->createDevice(); !result) {
        return result.error();
    }
    if (auto result = context->createSwapchain(width, height); !result) {
        return result.error();
    }
    if (auto result = context->createCommandResources(); !result) {
        return result.error();
    }
    if (auto result = context->createSyncResources(); !result) {
        return result.error();
    }

    return context;
}

Expected<std::unique_ptr<VulkanContext>, Error> VulkanContext::createHeadless(
    uint32_t width, uint32_t height, const PresentPolicy* present_policy,
    bool force_legacy_render_pass) {
    if (width == 0 || height == 0) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::createHeadless: invalid extent"};
    }

    std::unique_ptr<VulkanContext> context(new VulkanContext());
    context->headless_ = true;
    context->setPresentPolicy(present_policy);
    context->prefer_legacy_render_pass_ = force_legacy_render_pass;
    context->width_ = width;
    context->height_ = height;
    context->extent_ = VkExtent2D{width, height};
    context->swapchain_format_ = VK_FORMAT_B8G8R8A8_SRGB;

    if (auto result = context->createInstance(); !result) {
        return result.error();
    }
    if (auto result = context->pickPhysicalDevice(); !result) {
        return result.error();
    }
    if (auto result = context->createDevice(); !result) {
        return result.error();
    }
    if (auto result = context->createCommandResources(); !result) {
        return result.error();
    }
    if (auto result = context->createSyncResources(); !result) {
        return result.error();
    }

    return context;
}

VulkanContext::~VulkanContext() {
    destroy();
}

void VulkanContext::destroy() noexcept {
    if (device_ != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device_);
    }

    for (VkSemaphore semaphore : image_available_) {
        if (semaphore != VK_NULL_HANDLE) {
            vkDestroySemaphore(device_, semaphore, nullptr);
        }
    }
    image_available_.clear();

    for (VkSemaphore semaphore : render_finished_) {
        if (semaphore != VK_NULL_HANDLE) {
            vkDestroySemaphore(device_, semaphore, nullptr);
        }
    }
    render_finished_.clear();

    for (VkFence fence : in_flight_) {
        if (fence != VK_NULL_HANDLE) {
            vkDestroyFence(device_, fence, nullptr);
        }
    }
    in_flight_.clear();

    for (AsyncJob& job : async_jobs_) {
        if (job.fence != VK_NULL_HANDLE) {
            vkDestroyFence(device_, job.fence, nullptr);
        }
        if (job.command_buffer != VK_NULL_HANDLE) {
            vkFreeCommandBuffers(device_, job.pool, 1, &job.command_buffer);
        }
        for (BufferAllocation& buffer : job.retained) {
            destroyBuffer(buffer);
        }
    }
    async_jobs_.clear();
    if (async_transfer_pool_ != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device_, async_transfer_pool_, nullptr);
        async_transfer_pool_ = VK_NULL_HANDLE;
    }
    if (async_compute_pool_ != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device_, async_compute_pool_, nullptr);
        async_compute_pool_ = VK_NULL_HANDLE;
    }

    if (upload_fence_ != VK_NULL_HANDLE) {
        vkDestroyFence(device_, upload_fence_, nullptr);
        upload_fence_ = VK_NULL_HANDLE;
    }
    if (upload_pool_ != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device_, upload_pool_, nullptr);
        upload_pool_ = VK_NULL_HANDLE;
    }

    for (VkCommandPool pool : command_pools_) {
        if (pool != VK_NULL_HANDLE) {
            vkDestroyCommandPool(device_, pool, nullptr);
        }
    }
    command_pools_.clear();
    command_buffers_.clear();

    destroySwapchainResources();

    for (auto& [buffer, entry] : policy_buffers_) {
        (void)buffer;
        if (entry.policy != nullptr) {
            entry.policy->free(entry.allocation);
        }
    }
    policy_buffers_.clear();
    for (auto& [image, entry] : policy_images_) {
        (void)image;
        if (entry.policy != nullptr) {
            entry.policy->free(entry.allocation);
        }
    }
    policy_images_.clear();
    allocator_ = nullptr;
    retired_allocators_.clear();

    if (timestamp_pool_ != VK_NULL_HANDLE) {
        vkDestroyQueryPool(device_, timestamp_pool_, nullptr);
        timestamp_pool_ = VK_NULL_HANDLE;
    }

#if defined(LOOM_VMA_FOUND)
    if (vma_allocator_ != VK_NULL_HANDLE) {
        vmaDestroyAllocator(vma_allocator_);
        vma_allocator_ = VK_NULL_HANDLE;
    }
#endif

    if (device_ != VK_NULL_HANDLE) {
        vkDestroyDevice(device_, nullptr);
        device_ = VK_NULL_HANDLE;
    }
    if (surface_ != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(instance_, surface_, nullptr);
        surface_ = VK_NULL_HANDLE;
    }
    if (instance_ != VK_NULL_HANDLE) {
#ifdef LOOM_VULKAN_VALIDATION_ENABLED
        if (debug_messenger_ != VK_NULL_HANDLE) {
            auto destroy_messenger =
                reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
                    vkGetInstanceProcAddr(instance_,
                                          "vkDestroyDebugUtilsMessengerEXT"));
            if (destroy_messenger != nullptr) {
                destroy_messenger(instance_, debug_messenger_, nullptr);
            }
            debug_messenger_ = VK_NULL_HANDLE;
        }
#endif
        vkDestroyInstance(instance_, nullptr);
        instance_ = VK_NULL_HANDLE;
    }
}

Expected<void, Error> VulkanContext::createInstance() {
    std::vector<const char*> extensions;
    if (!headless_) {
        uint32_t extension_count = 0;
        const char** required_extensions =
            glfwGetRequiredInstanceExtensions(&extension_count);
        if (required_extensions == nullptr || extension_count == 0) {
            return Error{Error::Code::VulkanCreationFailed,
                         "VulkanContext: GLFW did not provide Vulkan instance "
                         "extensions"};
        }
        extensions.assign(required_extensions,
                          required_extensions + extension_count);
    }

#ifdef LOOM_VULKAN_VALIDATION_ENABLED
    bool validation_available = false;
    uint32_t layer_count = 0;
    vkEnumerateInstanceLayerProperties(&layer_count, nullptr);
    std::vector<VkLayerProperties> layers(layer_count);
    if (layer_count > 0) {
        vkEnumerateInstanceLayerProperties(&layer_count, layers.data());
        for (const VkLayerProperties& layer : layers) {
            if (std::strcmp(layer.layerName,
                            "VK_LAYER_KHRONOS_validation") == 0) {
                validation_available = true;
                break;
            }
        }
    }

    uint32_t instance_extension_count = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &instance_extension_count,
                                           nullptr);
    std::vector<VkExtensionProperties> instance_extensions(
        instance_extension_count);
    if (instance_extension_count > 0) {
        vkEnumerateInstanceExtensionProperties(
            nullptr, &instance_extension_count, instance_extensions.data());
    }

    const bool debug_utils_available =
        VulkanContextHelpers::supportsExtension(instance_extensions, VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    if (debug_utils_available) {
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }
#endif

    VkApplicationInfo application{};
    application.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    application.pApplicationName = "Loom";
    application.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    application.pEngineName = "Loom";
    application.engineVersion = VK_MAKE_VERSION(0, 1, 0);
    application.apiVersion = VK_API_VERSION_1_3;

    VkInstanceCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    create_info.pApplicationInfo = &application;
    create_info.enabledExtensionCount =
        static_cast<uint32_t>(extensions.size());
    create_info.ppEnabledExtensionNames = extensions.data();

#ifdef LOOM_VULKAN_VALIDATION_ENABLED
    const char* validation_layers[] = {"VK_LAYER_KHRONOS_validation"};
    if (validation_available) {
        create_info.enabledLayerCount = 1;
        create_info.ppEnabledLayerNames = validation_layers;
    }
#endif

    const VkResult result =
        vkCreateInstance(&create_info, nullptr, &instance_);
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkCreateInstance", result);
    }

#ifdef LOOM_VULKAN_VALIDATION_ENABLED
    if (debug_utils_available) {
        auto create_messenger =
            reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
                vkGetInstanceProcAddr(instance_,
                                      "vkCreateDebugUtilsMessengerEXT"));
        if (create_messenger != nullptr) {
            VkDebugUtilsMessengerCreateInfoEXT messenger_info{};
            messenger_info.sType =
                VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
            messenger_info.messageSeverity =
                VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
            messenger_info.messageType =
                VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
            messenger_info.pfnUserCallback = debugCallback;
            create_messenger(instance_, &messenger_info, nullptr,
                             &debug_messenger_);
        }
    }
#endif
    return {};
}

Expected<void, Error> VulkanContext::createSurface(void* native_window) {
    auto* window = static_cast<GLFWwindow*>(native_window);
    const VkResult result =
        glfwCreateWindowSurface(instance_, window, nullptr, &surface_);
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("glfwCreateWindowSurface", result);
    }
    return {};
}

Expected<void, Error> VulkanContext::pickPhysicalDevice() {
    uint32_t device_count = 0;
    VkResult result =
        vkEnumeratePhysicalDevices(instance_, &device_count, nullptr);
    if (result != VK_SUCCESS || device_count == 0) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext: no Vulkan physical devices found"};
    }

    std::vector<VkPhysicalDevice> devices(device_count);
    result = vkEnumeratePhysicalDevices(instance_, &device_count,
                                        devices.data());
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkEnumeratePhysicalDevices", result);
    }

    VkPhysicalDevice best_device = VK_NULL_HANDLE;
    uint32_t best_graphics = 0;
    uint32_t best_present = 0;
    uint32_t best_compute_family = 0;
    uint32_t best_transfer_family = 0;
    bool best_compute = false;
    bool best_timestamps = false;
    bool best_dedicated_compute = false;
    bool best_dedicated_transfer = false;
    int best_score = -1;

    for (VkPhysicalDevice device : devices) {
        uint32_t extension_count = 0;
        result = vkEnumerateDeviceExtensionProperties(
            device, nullptr, &extension_count, nullptr);
        if (result != VK_SUCCESS || extension_count == 0) {
            continue;
        }
        std::vector<VkExtensionProperties> extensions(extension_count);
        result = vkEnumerateDeviceExtensionProperties(
            device, nullptr, &extension_count, extensions.data());
        if (result != VK_SUCCESS ||
            (!headless_ &&
             !VulkanContextHelpers::supportsExtension(extensions, VK_KHR_SWAPCHAIN_EXTENSION_NAME))) {
            continue;
        }

        uint32_t family_count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(device, &family_count,
                                                 nullptr);
        if (family_count == 0) {
            continue;
        }
        std::vector<VkQueueFamilyProperties> families(family_count);
        vkGetPhysicalDeviceQueueFamilyProperties(device, &family_count,
                                                 families.data());

        int graphics_family = -1;
        int present_family = -1;
        bool compute_capable = false;
        for (uint32_t index = 0; index < family_count; ++index) {
            if ((families[index].queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0) {
                continue;
            }
            const bool has_compute =
                (families[index].queueFlags & VK_QUEUE_COMPUTE_BIT) != 0;
            if (graphics_family < 0 || has_compute) {
                graphics_family = static_cast<int>(index);
                compute_capable = has_compute;
                if (has_compute) {
                    break;
                }
            }
        }
        if (graphics_family < 0) {
            continue;
        }
        const bool timestamp_capable =
            families[graphics_family].timestampValidBits > 0;

        int compute_family = -1;
        int transfer_family = -1;
        for (uint32_t index = 0; index < family_count; ++index) {
            const VkQueueFlags flags = families[index].queueFlags;
            if (compute_family < 0 &&
                (flags & VK_QUEUE_COMPUTE_BIT) != 0 &&
                (flags & VK_QUEUE_GRAPHICS_BIT) == 0) {
                compute_family = static_cast<int>(index);
            }
            if (transfer_family < 0 &&
                (flags & VK_QUEUE_TRANSFER_BIT) != 0 &&
                (flags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT)) ==
                    0) {
                transfer_family = static_cast<int>(index);
            }
        }
        const bool dedicated_compute =
            compute_family >= 0 && compute_family != graphics_family &&
            std::getenv("LOOM_DISABLE_DEDICATED_COMPUTE_QUEUE") == nullptr;
        const bool dedicated_transfer =
            transfer_family >= 0 && transfer_family != graphics_family &&
            std::getenv("LOOM_DISABLE_DEDICATED_TRANSFER_QUEUE") == nullptr;
        if (compute_family < 0 || !dedicated_compute) {
            compute_family = graphics_family;
        }
        if (transfer_family < 0 || !dedicated_transfer) {
            transfer_family = graphics_family;
        }

        if (headless_) {
            present_family = graphics_family;
        } else {
            VkBool32 present_supported = VK_FALSE;
            result = vkGetPhysicalDeviceSurfaceSupportKHR(
                device, static_cast<uint32_t>(graphics_family), surface_,
                &present_supported);
            if (result == VK_SUCCESS && present_supported == VK_TRUE) {
                present_family = graphics_family;
            } else {
                for (uint32_t index = 0; index < family_count; ++index) {
                    result = vkGetPhysicalDeviceSurfaceSupportKHR(
                        device, index, surface_, &present_supported);
                    if (result == VK_SUCCESS &&
                        present_supported == VK_TRUE) {
                        present_family = static_cast<int>(index);
                        break;
                    }
                }
            }
            if (present_family < 0) {
                continue;
            }

            uint32_t format_count = 0;
            vkGetPhysicalDeviceSurfaceFormatsKHR(
                device, surface_, &format_count, nullptr);
            uint32_t mode_count = 0;
            vkGetPhysicalDeviceSurfacePresentModesKHR(
                device, surface_, &mode_count, nullptr);
            if (format_count == 0 || mode_count == 0) {
                continue;
            }
        }

        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(device, &properties);
        int score = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU
                        ? 100
                        : (properties.deviceType ==
                                   VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU
                               ? 50
                               : 10);
        if (graphics_family == present_family) {
            score += 5;
        }
        if (VulkanContextHelpers::supportsExtension(extensions,
                              VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME)) {
            score += 20;
        }

        if (score > best_score) {
            best_score = score;
            best_device = device;
            best_graphics = static_cast<uint32_t>(graphics_family);
            best_present = static_cast<uint32_t>(present_family);
            best_compute = compute_capable;
            best_timestamps = timestamp_capable;
            best_compute_family = static_cast<uint32_t>(compute_family);
            best_transfer_family = static_cast<uint32_t>(transfer_family);
            best_dedicated_compute = dedicated_compute;
            best_dedicated_transfer = dedicated_transfer;
        }
    }

    if (best_device == VK_NULL_HANDLE) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext: no physical device supports graphics and "
                     "present queues with swapchain support"};
    }

    physical_device_ = best_device;
    graphics_family_ = best_graphics;
    present_family_ = best_present;
    compute_family_ = best_compute_family;
    transfer_family_ = best_transfer_family;
    compute_capable_ = best_compute;
    timestamp_supported_ = best_timestamps;
    dedicated_compute_ = best_dedicated_compute;
    dedicated_transfer_ = best_dedicated_transfer;
    return {};
}

Expected<void, Error> VulkanContext::createDevice() {
    const float priority = 1.0f;
    std::array<VkDeviceQueueCreateInfo, 4> queue_infos{};
    uint32_t queue_info_count = 0;
    const auto add_family = [&](uint32_t family) {
        for (uint32_t index = 0; index < queue_info_count; ++index) {
            if (queue_infos[index].queueFamilyIndex == family) {
                return;
            }
        }
        VkDeviceQueueCreateInfo& info = queue_infos[queue_info_count++];
        info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        info.queueFamilyIndex = family;
        info.queueCount = 1;
        info.pQueuePriorities = &priority;
    };
    add_family(graphics_family_);
    add_family(present_family_);
    add_family(compute_family_);
    add_family(transfer_family_);

    uint32_t extension_count = 0;
    vkEnumerateDeviceExtensionProperties(physical_device_, nullptr,
                                         &extension_count, nullptr);
    std::vector<VkExtensionProperties> available_extensions(extension_count);
    if (extension_count > 0) {
        vkEnumerateDeviceExtensionProperties(physical_device_, nullptr,
                                             &extension_count,
                                             available_extensions.data());
    }

    std::vector<const char*> extensions;
    if (!headless_) {
        if (!VulkanContextHelpers::supportsExtension(available_extensions,
                               VK_KHR_SWAPCHAIN_EXTENSION_NAME)) {
            return Error{Error::Code::VulkanCreationFailed,
                         "VulkanContext: device does not support swapchain"};
        }
        extensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    }

    const bool push_descriptor_requested =
        std::getenv("LOOM_DISABLE_PUSH_DESCRIPTOR") == nullptr;
    if (push_descriptor_requested &&
        VulkanContextHelpers::supportsExtension(available_extensions,
                          VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME)) {
        extensions.push_back(VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME);
        push_descriptor_ = true;
    }
    if (VulkanContextHelpers::supportsExtension(available_extensions,
                          VK_EXT_SHADER_VIEWPORT_INDEX_LAYER_EXTENSION_NAME)) {
        extensions.push_back(
            VK_EXT_SHADER_VIEWPORT_INDEX_LAYER_EXTENSION_NAME);
    }

    VkPhysicalDeviceTimelineSemaphoreFeatures timeline_features{};
    timeline_features.sType =
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES;

    VkPhysicalDeviceDynamicRenderingFeatures dynamic_rendering_features{};
    dynamic_rendering_features.sType =
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES;
    dynamic_rendering_features.pNext = &timeline_features;

    VkPhysicalDeviceDescriptorIndexingFeatures descriptor_indexing_features{};
    descriptor_indexing_features.sType =
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_INDEXING_FEATURES;
    descriptor_indexing_features.pNext = &dynamic_rendering_features;

    VkPhysicalDeviceShaderDrawParametersFeatures shader_draw_features{};
    shader_draw_features.sType =
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_DRAW_PARAMETERS_FEATURES;
    shader_draw_features.pNext = &descriptor_indexing_features;

    VkPhysicalDeviceFeatures2 features{};
    features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features.pNext = &shader_draw_features;
    vkGetPhysicalDeviceFeatures2(physical_device_, &features);
    geometry_shader_ = features.features.geometryShader == VK_TRUE;
    tessellation_shader_ = features.features.tessellationShader == VK_TRUE;
    fill_mode_non_solid_ = features.features.fillModeNonSolid == VK_TRUE;
    multi_viewport_ = features.features.multiViewport == VK_TRUE;
    wide_lines_ = features.features.wideLines == VK_TRUE;
    pipeline_statistics_query_ =
        features.features.pipelineStatisticsQuery == VK_TRUE;
    occlusion_query_ = true;
    occlusion_query_precise_ =
        features.features.occlusionQueryPrecise == VK_TRUE;
    sampler_anisotropy_ = features.features.samplerAnisotropy == VK_TRUE;

    if (std::getenv("LOOM_DISABLE_DESCRIPTOR_INDEXING") != nullptr) {
        descriptor_indexing_features.runtimeDescriptorArray = VK_FALSE;
        descriptor_indexing_features.descriptorBindingPartiallyBound =
            VK_FALSE;
        descriptor_indexing_features.shaderSampledImageArrayNonUniformIndexing =
            VK_FALSE;
        descriptor_indexing_features
            .descriptorBindingSampledImageUpdateAfterBind = VK_FALSE;
        descriptor_indexing_features
            .descriptorBindingStorageImageUpdateAfterBind = VK_FALSE;
    }
    runtime_descriptor_array_ =
        descriptor_indexing_features.runtimeDescriptorArray == VK_TRUE &&
        descriptor_indexing_features.descriptorBindingPartiallyBound ==
            VK_TRUE;
    descriptor_indexing_ =
        runtime_descriptor_array_ &&
        descriptor_indexing_features
                .shaderSampledImageArrayNonUniformIndexing == VK_TRUE;
    update_after_bind_ =
        descriptor_indexing_features
                .descriptorBindingSampledImageUpdateAfterBind == VK_TRUE &&
        descriptor_indexing_features
                .descriptorBindingStorageImageUpdateAfterBind == VK_TRUE;

    if (std::getenv("LOOM_DISABLE_MULTI_DRAW_INDIRECT") != nullptr) {
        features.features.multiDrawIndirect = VK_FALSE;
    }
    if (std::getenv("LOOM_DISABLE_DRAW_INDIRECT_FIRST_INSTANCE") != nullptr) {
        features.features.drawIndirectFirstInstance = VK_FALSE;
    }
    if (std::getenv("LOOM_DISABLE_SHADER_DRAW_PARAMETERS") != nullptr) {
        shader_draw_features.shaderDrawParameters = VK_FALSE;
    }
    if (std::getenv("LOOM_DISABLE_FILL_MODE_NON_SOLID") != nullptr) {
        features.features.fillModeNonSolid = VK_FALSE;
    }
    if (std::getenv("LOOM_DISABLE_MULTI_VIEWPORT") != nullptr) {
        features.features.multiViewport = VK_FALSE;
    }
    multi_draw_indirect_ = features.features.multiDrawIndirect == VK_TRUE;
    draw_indirect_first_instance_ =
        features.features.drawIndirectFirstInstance == VK_TRUE;
    shader_draw_parameters_ =
        shader_draw_features.shaderDrawParameters == VK_TRUE;
    fill_mode_non_solid_ = features.features.fillModeNonSolid == VK_TRUE;
    multi_viewport_ = features.features.multiViewport == VK_TRUE;

    const bool force_legacy =
        prefer_legacy_render_pass_ ||
        std::getenv("LOOM_FORCE_LEGACY_RENDER_PASS") != nullptr;
    const bool has_dynamic_rendering =
        !force_legacy &&
        VulkanContextHelpers::supportsExtension(available_extensions,
                          VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME) &&
        dynamic_rendering_features.dynamicRendering == VK_TRUE;
    if (has_dynamic_rendering) {
        extensions.push_back(VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME);
        dynamic_rendering_ = true;
    } else {
        dynamic_rendering_features.dynamicRendering = VK_FALSE;
    }
    timeline_semaphore_ = timeline_features.timelineSemaphore == VK_TRUE;

    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(physical_device_, &properties);
    max_viewports_ = properties.limits.maxViewports == 0
                         ? 1
                         : properties.limits.maxViewports;
    max_color_attachments_ = properties.limits.maxColorAttachments == 0
                                 ? 1
                                 : properties.limits.maxColorAttachments;
    max_sampler_anisotropy_ =
        properties.limits.maxSamplerAnisotropy == 0.0f
            ? 1.0f
            : properties.limits.maxSamplerAnisotropy;
    max_line_width_ = wide_lines_ && properties.limits.lineWidthRange[1] > 0.0f
                          ? properties.limits.lineWidthRange[1]
                          : 1.0f;

    VkDeviceCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    create_info.pNext = &features;
    create_info.queueCreateInfoCount = queue_info_count;
    create_info.pQueueCreateInfos = queue_infos.data();
    create_info.pEnabledFeatures = nullptr;
    create_info.enabledExtensionCount =
        static_cast<uint32_t>(extensions.size());
    create_info.ppEnabledExtensionNames = extensions.data();

    const VkResult result =
        vkCreateDevice(physical_device_, &create_info, nullptr, &device_);
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkCreateDevice", result);
    }

    vkGetDeviceQueue(device_, graphics_family_, 0, &graphics_queue_);
    vkGetDeviceQueue(device_, present_family_, 0, &present_queue_);
    compute_queue_ = compute_family_ == graphics_family_
                         ? graphics_queue_
                         : VK_NULL_HANDLE;
    if (compute_queue_ == VK_NULL_HANDLE) {
        vkGetDeviceQueue(device_, compute_family_, 0, &compute_queue_);
    }
    transfer_queue_ = transfer_family_ == graphics_family_
                          ? graphics_queue_
                          : VK_NULL_HANDLE;
    if (transfer_queue_ == VK_NULL_HANDLE) {
        vkGetDeviceQueue(device_, transfer_family_, 0, &transfer_queue_);
    }

    const auto create_async_pool = [&](uint32_t family,
                                       VkCommandPool& pool) -> bool {
        VkCommandPoolCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT |
                     VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        info.queueFamilyIndex = family;
        return vkCreateCommandPool(device_, &info, nullptr, &pool) ==
               VK_SUCCESS;
    };
    if (!create_async_pool(transfer_family_, async_transfer_pool_)) {
        async_transfer_pool_ = VK_NULL_HANDLE;
    }
    if (!create_async_pool(compute_family_, async_compute_pool_)) {
        async_compute_pool_ = VK_NULL_HANDLE;
    }

    if (dynamic_rendering_) {
        begin_rendering_ = reinterpret_cast<PFN_vkCmdBeginRenderingKHR>(
            vkGetDeviceProcAddr(device_, "vkCmdBeginRenderingKHR"));
        end_rendering_ = reinterpret_cast<PFN_vkCmdEndRenderingKHR>(
            vkGetDeviceProcAddr(device_, "vkCmdEndRenderingKHR"));
        if (begin_rendering_ == nullptr || end_rendering_ == nullptr) {
            dynamic_rendering_ = false;
        }
    }
    if (push_descriptor_) {
        push_descriptor_set_ = reinterpret_cast<PFN_vkCmdPushDescriptorSetKHR>(
            vkGetDeviceProcAddr(device_, "vkCmdPushDescriptorSetKHR"));
        if (push_descriptor_set_ == nullptr) {
            push_descriptor_ = false;
        }
    }

    if (timestamp_supported_) {
        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(physical_device_, &properties);
        timestamp_period_ = properties.limits.timestampPeriod;

        VkQueryPoolCreateInfo query_info{};
        query_info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        query_info.queryType = VK_QUERY_TYPE_TIMESTAMP;
        query_info.queryCount = kMaxFramesInFlight * 2;
        if (vkCreateQueryPool(device_, &query_info, nullptr,
                              &timestamp_pool_) != VK_SUCCESS) {
            timestamp_pool_ = VK_NULL_HANDLE;
            timestamp_supported_ = false;
        }
    }

#if defined(LOOM_VMA_FOUND)
    VmaAllocatorCreateInfo allocator_info{};
    allocator_info.instance = instance_;
    allocator_info.physicalDevice = physical_device_;
    allocator_info.device = device_;
    allocator_info.vulkanApiVersion = VK_API_VERSION_1_3;
    if (vmaCreateAllocator(&allocator_info, &vma_allocator_) != VK_SUCCESS) {
        vma_allocator_ = VK_NULL_HANDLE;
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::createDevice: vmaCreateAllocator failed"};
    }
#endif
    return {};
}

Expected<void, Error> VulkanContext::createSwapchain(uint32_t width,
                                                     uint32_t height) {
    if (device_ == VK_NULL_HANDLE) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext: device is not ready"};
    }

    VkSurfaceCapabilitiesKHR capabilities{};
    VkResult result = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(
        physical_device_, surface_, &capabilities);
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkGetPhysicalDeviceSurfaceCapabilitiesKHR",
                           result);
    }

    VkExtent2D extent{};
    if (capabilities.currentExtent.width !=
        std::numeric_limits<uint32_t>::max()) {
        extent = capabilities.currentExtent;
    } else {
        extent.width =
            clampExtent(width, capabilities.minImageExtent.width,
                        capabilities.maxImageExtent.width);
        extent.height =
            clampExtent(height, capabilities.minImageExtent.height,
                        capabilities.maxImageExtent.height);
    }
    if (extent.width == 0 || extent.height == 0) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext: swapchain extent is zero"};
    }

    uint32_t format_count = 0;
    result = vkGetPhysicalDeviceSurfaceFormatsKHR(physical_device_, surface_,
                                                  &format_count, nullptr);
    if (result != VK_SUCCESS || format_count == 0) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext: surface has no formats"};
    }
    std::vector<VkSurfaceFormatKHR> formats(format_count);
    result = vkGetPhysicalDeviceSurfaceFormatsKHR(
        physical_device_, surface_, &format_count, formats.data());
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkGetPhysicalDeviceSurfaceFormatsKHR", result);
    }

    VkSurfaceFormatKHR surface_format = formats.front();
    for (const VkSurfaceFormatKHR& candidate : formats) {
        if (candidate.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR &&
            (candidate.format == VK_FORMAT_B8G8R8A8_SRGB ||
             candidate.format == VK_FORMAT_R8G8B8A8_SRGB)) {
            surface_format = candidate;
            break;
        }
    }

    uint32_t mode_count = 0;
    result = vkGetPhysicalDeviceSurfacePresentModesKHR(
        physical_device_, surface_, &mode_count, nullptr);
    if (result != VK_SUCCESS || mode_count == 0) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext: surface has no present modes"};
    }
    std::vector<VkPresentModeKHR> modes(mode_count);
    result = vkGetPhysicalDeviceSurfacePresentModesKHR(
        physical_device_, surface_, &mode_count, modes.data());
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkGetPhysicalDeviceSurfacePresentModesKHR",
                           result);
    }

    const PresentMode available_modes[] = {
        PresentMode::Fifo, PresentMode::FifoRelaxed, PresentMode::Mailbox,
        PresentMode::Immediate};
    std::vector<PresentMode> supported_modes;
    supported_modes.reserve(std::size(available_modes));
    for (PresentMode mode : available_modes) {
        if (std::find(modes.begin(), modes.end(), VulkanContextHelpers::toVulkan(mode)) !=
            modes.end()) {
            supported_modes.push_back(mode);
        }
    }

    const PresentMode resolved =
        present_policy_ != nullptr
            ? present_policy_->resolveMode(supported_modes)
            : present_mode_;
    resolved_present_mode_ = resolved;

    const VkPresentModeKHR desired = VulkanContextHelpers::toVulkan(resolved);
    VkPresentModeKHR selected_mode = VK_PRESENT_MODE_FIFO_KHR;
    for (VkPresentModeKHR mode : modes) {
        if (mode == desired) {
            selected_mode = mode;
            break;
        }
    }
    if (selected_mode != desired) {
        resolved_present_mode_ = PresentMode::Fifo;
        std::fprintf(stderr,
                     "loom: present mode %s is unsupported; falling back to "
                     "Fifo\n",
                     VulkanContextHelpers::modeName(resolved));
    }

    uint32_t image_count = capabilities.minImageCount + 1;
    if (capabilities.maxImageCount > 0 &&
        image_count > capabilities.maxImageCount) {
        image_count = capabilities.maxImageCount;
    }

    VkCompositeAlphaFlagBitsKHR composite_alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    if ((capabilities.supportedCompositeAlpha &
         VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR) == 0) {
        const VkCompositeAlphaFlagBitsKHR candidates[] = {
            VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
            VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
            VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR,
        };
        for (VkCompositeAlphaFlagBitsKHR candidate : candidates) {
            if ((capabilities.supportedCompositeAlpha & candidate) != 0) {
                composite_alpha = candidate;
                break;
            }
        }
    }

    const uint32_t family_indices[] = {graphics_family_, present_family_};
    const bool shared = graphics_family_ != present_family_;

    VkSwapchainCreateInfoKHR create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    create_info.surface = surface_;
    create_info.minImageCount = image_count;
    create_info.imageFormat = surface_format.format;
    create_info.imageColorSpace = surface_format.colorSpace;
    create_info.imageExtent = extent;
    create_info.imageArrayLayers = 1;
    create_info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                             VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    create_info.imageSharingMode =
        shared ? VK_SHARING_MODE_CONCURRENT : VK_SHARING_MODE_EXCLUSIVE;
    create_info.queueFamilyIndexCount = shared ? 2u : 0u;
    create_info.pQueueFamilyIndices = shared ? family_indices : nullptr;
    create_info.preTransform = capabilities.currentTransform;
    create_info.compositeAlpha = composite_alpha;
    create_info.presentMode = selected_mode;
    create_info.clipped = VK_TRUE;
    create_info.oldSwapchain = swapchain_;

    VkSwapchainKHR new_swapchain = VK_NULL_HANDLE;
    if (VulkanContextHelpers::testFailureEnabled("LOOM_TEST_FAIL_SWAPCHAIN")) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::createSwapchain: injected failure"};
    }
    result = vkCreateSwapchainKHR(device_, &create_info, nullptr,
                                  &new_swapchain);
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkCreateSwapchainKHR", result);
    }

    uint32_t actual_image_count = 0;
    result = vkGetSwapchainImagesKHR(device_, new_swapchain,
                                     &actual_image_count, nullptr);
    if (result != VK_SUCCESS || actual_image_count == 0) {
        vkDestroySwapchainKHR(device_, new_swapchain, nullptr);
        abandonSwapchainAfterFailure();
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext: swapchain reported no images"};
    }
    std::vector<VkImage> new_images(actual_image_count);
    result = vkGetSwapchainImagesKHR(device_, new_swapchain,
                                     &actual_image_count, new_images.data());
    if (result != VK_SUCCESS) {
        vkDestroySwapchainKHR(device_, new_swapchain, nullptr);
        abandonSwapchainAfterFailure();
        return VulkanContextHelpers::vulkanError("vkGetSwapchainImagesKHR", result);
    }

    std::vector<VkImageView> new_views(actual_image_count, VK_NULL_HANDLE);
    for (uint32_t index = 0; index < actual_image_count; ++index) {
        VkImageViewCreateInfo view_info{};
        view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        view_info.image = new_images[index];
        view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view_info.format = surface_format.format;
        view_info.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
        view_info.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
        view_info.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
        view_info.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
        view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        view_info.subresourceRange.baseMipLevel = 0;
        view_info.subresourceRange.levelCount = 1;
        view_info.subresourceRange.baseArrayLayer = 0;
        view_info.subresourceRange.layerCount = 1;

        result = vkCreateImageView(device_, &view_info, nullptr,
                                   &new_views[index]);
        if (result != VK_SUCCESS) {
            for (VkImageView view : new_views) {
                if (view != VK_NULL_HANDLE) {
                    vkDestroyImageView(device_, view, nullptr);
                }
            }
            vkDestroySwapchainKHR(device_, new_swapchain, nullptr);
            abandonSwapchainAfterFailure();
            return VulkanContextHelpers::vulkanError("vkCreateImageView", result);
        }
    }

    std::vector<VkSemaphore> new_render_finished(actual_image_count,
                                                 VK_NULL_HANDLE);
    VkSemaphoreCreateInfo semaphore_info{};
    semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    for (uint32_t index = 0; index < actual_image_count; ++index) {
        result = vkCreateSemaphore(device_, &semaphore_info, nullptr,
                                   &new_render_finished[index]);
        if (result != VK_SUCCESS) {
            for (VkSemaphore semaphore : new_render_finished) {
                if (semaphore != VK_NULL_HANDLE) {
                    vkDestroySemaphore(device_, semaphore, nullptr);
                }
            }
            for (VkImageView view : new_views) {
                vkDestroyImageView(device_, view, nullptr);
            }
            vkDestroySwapchainKHR(device_, new_swapchain, nullptr);
            abandonSwapchainAfterFailure();
            return VulkanContextHelpers::vulkanError("vkCreateSemaphore", result);
        }
    }

    for (VkImageView view : image_views_) {
        vkDestroyImageView(device_, view, nullptr);
    }
    for (VkSemaphore semaphore : render_finished_) {
        vkDestroySemaphore(device_, semaphore, nullptr);
    }
    if (swapchain_ != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(device_, swapchain_, nullptr);
    }

    swapchain_ = new_swapchain;
    swapchain_format_ = surface_format.format;
    swapchain_color_space_ = surface_format.colorSpace;
    extent_ = extent;
    width_ = width;
    height_ = height;
    images_ = std::move(new_images);
    image_views_ = std::move(new_views);
    render_finished_ = std::move(new_render_finished);
    image_layouts_.assign(images_.size(), VK_IMAGE_LAYOUT_UNDEFINED);
    recreate_pending_ = false;
    return {};
}

Expected<void, Error> VulkanContext::createCommandResources() {
    command_pools_.resize(kMaxFramesInFlight, VK_NULL_HANDLE);
    command_buffers_.resize(kMaxFramesInFlight, VK_NULL_HANDLE);

    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool_info.queueFamilyIndex = graphics_family_;

    VkCommandBufferAllocateInfo allocate_info{};
    allocate_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocate_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocate_info.commandBufferCount = 1;

    for (uint32_t slot = 0; slot < kMaxFramesInFlight; ++slot) {
        VkResult result =
            vkCreateCommandPool(device_, &pool_info, nullptr,
                                &command_pools_[slot]);
        if (result != VK_SUCCESS) {
            return VulkanContextHelpers::vulkanError("vkCreateCommandPool", result);
        }
        allocate_info.commandPool = command_pools_[slot];
        result = vkAllocateCommandBuffers(device_, &allocate_info,
                                          &command_buffers_[slot]);
        if (result != VK_SUCCESS) {
            return VulkanContextHelpers::vulkanError("vkAllocateCommandBuffers", result);
        }
    }

    VkCommandPoolCreateInfo upload_pool_info{};
    upload_pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    upload_pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT |
                             VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    upload_pool_info.queueFamilyIndex = graphics_family_;
    VkResult result =
        vkCreateCommandPool(device_, &upload_pool_info, nullptr, &upload_pool_);
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkCreateCommandPool", result);
    }

    VkFenceCreateInfo upload_fence_info{};
    upload_fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    result = vkCreateFence(device_, &upload_fence_info, nullptr,
                           &upload_fence_);
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkCreateFence", result);
    }
    return {};
}

Expected<void, Error> VulkanContext::createSyncResources() {
    image_available_.resize(kMaxFramesInFlight, VK_NULL_HANDLE);
    in_flight_.resize(kMaxFramesInFlight, VK_NULL_HANDLE);

    VkSemaphoreCreateInfo semaphore_info{};
    semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

    VkFenceCreateInfo fence_info{};
    fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fence_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    for (uint32_t slot = 0; slot < kMaxFramesInFlight; ++slot) {
        VkResult result = vkCreateSemaphore(device_, &semaphore_info, nullptr,
                                            &image_available_[slot]);
        if (result != VK_SUCCESS) {
            return VulkanContextHelpers::vulkanError("vkCreateSemaphore", result);
        }
        result = vkCreateFence(device_, &fence_info, nullptr,
                               &in_flight_[slot]);
        if (result != VK_SUCCESS) {
            return VulkanContextHelpers::vulkanError("vkCreateFence", result);
        }
    }
    return {};
}

void VulkanContext::destroySwapchainResources() noexcept {
    for (VkImageView view : image_views_) {
        if (view != VK_NULL_HANDLE) {
            vkDestroyImageView(device_, view, nullptr);
        }
    }
    image_views_.clear();
    images_.clear();

    if (swapchain_ != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(device_, swapchain_, nullptr);
        swapchain_ = VK_NULL_HANDLE;
    }
}

void VulkanContext::recoverAcquiredImage(uint32_t slot) noexcept {
    recreate_pending_ = true;
    if (device_ == VK_NULL_HANDLE) {
        return;
    }
    if (slot < image_available_.size()) {
        // The acquire may have left the binary semaphore signaled; replace it
        // so a later acquire starts from a clean state. The acquired image is
        // released when the old swapchain is destroyed during recreation.
        if (image_available_[slot] != VK_NULL_HANDLE) {
            vkDestroySemaphore(device_, image_available_[slot], nullptr);
            image_available_[slot] = VK_NULL_HANDLE;
        }
        VkSemaphoreCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        if (vkCreateSemaphore(device_, &info, nullptr,
                              &image_available_[slot]) != VK_SUCCESS) {
            image_available_[slot] = VK_NULL_HANDLE;
        }
    }
}

void VulkanContext::recoverFrameSlot(uint32_t slot, VkFence fence) noexcept {
    if (device_ == VK_NULL_HANDLE) {
        return;
    }
    VkFence target = fence;
    if (target == VK_NULL_HANDLE && slot < in_flight_.size()) {
        target = in_flight_[slot];
    }
    if (target == VK_NULL_HANDLE) {
        return;
    }
    // The fence was reset in beginFrame but the submission never happened.
    // An empty queue submission re-signals it once preceding work completes.
    (void)vkResetFences(device_, 1, &target);
    (void)vkQueueSubmit(graphics_queue_, 0, nullptr, target);
}

void VulkanContext::abandonSwapchainAfterFailure() noexcept {
    recreate_pending_ = true;
    if (device_ == VK_NULL_HANDLE) {
        swapchain_ = VK_NULL_HANDLE;
        return;
    }
    // A new swapchain was created, which retires the old one. Discard the old
    // resources so the next recreate starts from a clean state.
    (void)vkDeviceWaitIdle(device_);
    for (VkImageView view : image_views_) {
        if (view != VK_NULL_HANDLE) {
            vkDestroyImageView(device_, view, nullptr);
        }
    }
    image_views_.clear();
    images_.clear();
    for (VkSemaphore semaphore : render_finished_) {
        if (semaphore != VK_NULL_HANDLE) {
            vkDestroySemaphore(device_, semaphore, nullptr);
        }
    }
    render_finished_.clear();
    if (swapchain_ != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(device_, swapchain_, nullptr);
        swapchain_ = VK_NULL_HANDLE;
    }
    image_layouts_.clear();
}

Expected<void, Error> VulkanContext::recreate(uint32_t width,
                                              uint32_t height,
                                              bool* recreated) {
    if (recreated != nullptr) {
        *recreated = false;
    }
    if (device_ == VK_NULL_HANDLE) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::recreate: device is not ready"};
    }
    if (width == 0 || height == 0) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::recreate: window is minimized"};
    }
    if (headless_) {
        if (width == width_ && height == height_ && !recreate_pending_) {
            return {};
        }
        width_ = width;
        height_ = height;
        extent_ = VkExtent2D{width, height};
        recreate_pending_ = false;
        if (recreated != nullptr) {
            *recreated = true;
        }
        return {};
    }
    if (width == width_ && height == height_ && !recreate_pending_ &&
        swapchain_ != VK_NULL_HANDLE) {
        return {};
    }

    const VkResult idle = vkDeviceWaitIdle(device_);
    if (idle != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkDeviceWaitIdle", idle);
    }
    auto result = createSwapchain(width, height);
    if (result && recreated != nullptr) {
        *recreated = true;
    }
    return result;
}

Expected<uint32_t, Error> VulkanContext::beginFrame(
    uint32_t slot, VkFence wait_fence, VkCommandPool command_pool,
    VkCommandBuffer command_buffer) {
    if (slot >= kMaxFramesInFlight ||
        (!headless_ && swapchain_ == VK_NULL_HANDLE)) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::beginFrame: invalid frame slot or "
                     "swapchain"};
    }
    current_frame_slot_ = slot;

    VkFence frame_fence =
        wait_fence != VK_NULL_HANDLE ? wait_fence : in_flight_[slot];
    VkResult result = vkWaitForFences(device_, 1, &frame_fence, VK_TRUE,
                                      std::numeric_limits<uint64_t>::max());
    if (result != VK_SUCCESS) {
        return VulkanContextHelpers::vulkanError("vkWaitForFences", result);
    }

    if (timestamp_pool_ != VK_NULL_HANDLE && timestamp_written_[slot]) {
        uint64_t timestamps[2]{};
        const VkResult query_result = vkGetQueryPoolResults(
            device_, timestamp_pool_, slot * 2, 2, sizeof(timestamps),
            timestamps, sizeof(uint64_t), VK_QUERY_RESULT_64_BIT);
        if (query_result == VK_SUCCESS && timestamps[1] >= timestamps[0]) {
            const double delta = static_cast<double>(timestamps[1] -
                                                     timestamps[0]);
            last_gpu_frame_time_seconds_ = static_cast<float>(
                delta * static_cast<double>(timestamp_period_) * 1.0e-9);
        }
        timestamp_written_[slot] = false;
    }

    uint32_t image_index = 0;
    bool acquired = false;
    if (!headless_) {
        if (VulkanContextHelpers::testFailureEnabled("LOOM_TEST_FAIL_ACQUIRE")) {
            recreate_pending_ = true;
            return Error{Error::Code::VulkanCreationFailed,
                         "VulkanContext::beginFrame: injected acquire failure"};
        }
        result = vkAcquireNextImageKHR(
            device_, swapchain_, std::numeric_limits<uint64_t>::max(),
            image_available_[slot], VK_NULL_HANDLE, &image_index);
        if (result == VK_ERROR_OUT_OF_DATE_KHR) {
            recreate_pending_ = true;
            return Error{Error::Code::VulkanCreationFailed,
                         "VulkanContext::beginFrame: swapchain is out of date"};
        }
        if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
            return VulkanContextHelpers::vulkanError("vkAcquireNextImageKHR", result);
        }
        if (result == VK_SUBOPTIMAL_KHR) {
            recreate_pending_ = true;
        }
        acquired = true;
    }

    if (acquired && VulkanContextHelpers::testFailureEnabled("LOOM_TEST_FAIL_AFTER_ACQUIRE")) {
        recoverAcquiredImage(slot);
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::beginFrame: injected post-acquire failure"};
    }

    VkCommandPool pool = command_pool != VK_NULL_HANDLE
                             ? command_pool
                             : command_pools_[slot];
    VkCommandBuffer buffer = command_buffer != VK_NULL_HANDLE
                                 ? command_buffer
                                 : command_buffers_[slot];
    result = vkResetCommandPool(device_, pool, 0);
    if (result != VK_SUCCESS) {
        if (acquired) {
            recoverAcquiredImage(slot);
        }
        return VulkanContextHelpers::vulkanError("vkResetCommandPool", result);
    }

    VkCommandBufferBeginInfo begin_info{};
    begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    result = vkBeginCommandBuffer(buffer, &begin_info);
    if (result != VK_SUCCESS) {
        if (acquired) {
            recoverAcquiredImage(slot);
        }
        return VulkanContextHelpers::vulkanError("vkBeginCommandBuffer", result);
    }

    if (timestamp_pool_ != VK_NULL_HANDLE) {
        vkCmdResetQueryPool(buffer, timestamp_pool_, slot * 2, 2);
        vkCmdWriteTimestamp(buffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                            timestamp_pool_, slot * 2);
    }

    result = vkResetFences(device_, 1, &frame_fence);
    if (result != VK_SUCCESS) {
        (void)vkEndCommandBuffer(buffer);
        if (acquired) {
            recoverAcquiredImage(slot);
        }
        return VulkanContextHelpers::vulkanError("vkResetFences", result);
    }

    return image_index;
}

Expected<void, Error> VulkanContext::endFrame(
    uint32_t slot, uint32_t image_index, VkSemaphore signal_timeline,
    uint64_t signal_value, VkFence signal_fence,
    VkCommandBuffer command_buffer,
    std::span<const VkSemaphore> extra_waits, bool* submitted,
    bool present) {
    if (submitted != nullptr) {
        *submitted = false;
    }
    if (slot >= kMaxFramesInFlight ||
        (!headless_ && image_index >= images_.size())) {
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::endFrame: invalid frame or image index"};
    }

    VkFence frame_fence =
        signal_fence != VK_NULL_HANDLE ? signal_fence : in_flight_[slot];
    VkCommandBuffer active_command_buffer =
        command_buffer != VK_NULL_HANDLE ? command_buffer
                                          : command_buffers_[slot];

    if (timestamp_pool_ != VK_NULL_HANDLE) {
        vkCmdWriteTimestamp(active_command_buffer,
                            VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                            timestamp_pool_, slot * 2 + 1);
    }

    VkResult result = vkEndCommandBuffer(active_command_buffer);
    if (result != VK_SUCCESS) {
        recoverFrameSlot(slot, frame_fence);
        return VulkanContextHelpers::vulkanError("vkEndCommandBuffer", result);
    }

    if (headless_) {
        std::vector<VkPipelineStageFlags> headless_wait_stages(
            extra_waits.size(), VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
        std::vector<uint64_t> headless_wait_values(extra_waits.size(), 0);
        VkSubmitInfo submit_info{};
        submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        if (!extra_waits.empty()) {
            submit_info.waitSemaphoreCount =
                static_cast<uint32_t>(extra_waits.size());
            submit_info.pWaitSemaphores = extra_waits.data();
            submit_info.pWaitDstStageMask = headless_wait_stages.data();
        }
        submit_info.commandBufferCount = 1;
        submit_info.pCommandBuffers = &active_command_buffer;
        if (signal_timeline != VK_NULL_HANDLE) {
            submit_info.signalSemaphoreCount = 1;
            submit_info.pSignalSemaphores = &signal_timeline;
        }

        VkTimelineSemaphoreSubmitInfo timeline_info{};
        if (signal_timeline != VK_NULL_HANDLE && signal_value != 0) {
            const uint64_t signal_values[1] = {signal_value};
            timeline_info.sType =
                VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO;
            timeline_info.waitSemaphoreValueCount =
                static_cast<uint32_t>(headless_wait_values.size());
            timeline_info.pWaitSemaphoreValues =
                headless_wait_values.empty() ? nullptr
                                             : headless_wait_values.data();
            timeline_info.signalSemaphoreValueCount = 1;
            timeline_info.pSignalSemaphoreValues = signal_values;
            submit_info.pNext = &timeline_info;
        }

        result = vkQueueSubmit(graphics_queue_, 1, &submit_info, frame_fence);
        if (result != VK_SUCCESS) {
            recoverFrameSlot(slot, frame_fence);
            return VulkanContextHelpers::vulkanError("vkQueueSubmit", result);
        }
        if (timestamp_pool_ != VK_NULL_HANDLE) {
            timestamp_written_[slot] = true;
        }
        if (submitted != nullptr) {
            *submitted = true;
        }
        return {};
    }

    std::vector<VkSemaphore> wait_semaphores;
    std::vector<VkPipelineStageFlags> wait_stages;
    wait_semaphores.reserve(1 + extra_waits.size());
    wait_stages.reserve(1 + extra_waits.size());
    wait_semaphores.push_back(image_available_[slot]);
    wait_stages.push_back(VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);
    for (VkSemaphore semaphore : extra_waits) {
        wait_semaphores.push_back(semaphore);
        wait_stages.push_back(VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    }
    std::vector<uint64_t> wait_values(wait_semaphores.size(), 0);

    const bool will_present =
        present && !VulkanContextHelpers::testFailureEnabled("LOOM_TEST_FAIL_PRESENT");
    VkSemaphore signal_semaphores[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    uint64_t signal_values[2] = {0, 0};
    uint32_t signal_count = 0;
    if (will_present) {
        signal_semaphores[signal_count] = render_finished_[image_index];
        ++signal_count;
    }
    if (signal_timeline != VK_NULL_HANDLE) {
        signal_semaphores[signal_count] = signal_timeline;
        signal_values[signal_count] = signal_value;
        ++signal_count;
    }

    VkSubmitInfo submit_info{};
    submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit_info.waitSemaphoreCount =
        static_cast<uint32_t>(wait_semaphores.size());
    submit_info.pWaitSemaphores = wait_semaphores.data();
    submit_info.pWaitDstStageMask = wait_stages.data();
    submit_info.commandBufferCount = 1;
    submit_info.pCommandBuffers = &active_command_buffer;
    submit_info.signalSemaphoreCount = signal_count;
    submit_info.pSignalSemaphores = signal_semaphores;

    VkTimelineSemaphoreSubmitInfo timeline_info{};
    if (signal_timeline != VK_NULL_HANDLE && signal_value != 0) {
        timeline_info.sType =
            VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO;
        timeline_info.waitSemaphoreValueCount =
            static_cast<uint32_t>(wait_values.size());
        timeline_info.pWaitSemaphoreValues = wait_values.data();
        timeline_info.signalSemaphoreValueCount = signal_count;
        timeline_info.pSignalSemaphoreValues = signal_values;
        submit_info.pNext = &timeline_info;
    }

    if (VulkanContextHelpers::testFailureEnabled("LOOM_TEST_FAIL_SUBMIT")) {
        recoverAcquiredImage(slot);
        recoverFrameSlot(slot, frame_fence);
        return Error{Error::Code::VulkanCreationFailed,
                     "VulkanContext::endFrame: injected submit failure"};
    }
    result = vkQueueSubmit(graphics_queue_, 1, &submit_info, frame_fence);
    if (result != VK_SUCCESS) {
        recoverFrameSlot(slot, frame_fence);
        return VulkanContextHelpers::vulkanError("vkQueueSubmit", result);
    }
    if (timestamp_pool_ != VK_NULL_HANDLE) {
        timestamp_written_[slot] = true;
    }
    if (submitted != nullptr) {
        *submitted = true;
    }
    if (!will_present) {
        // The image was acquired but not presented; rebuild the swapchain so
        // the acquired image is released on the next frame. The render_finished
        // semaphore is intentionally not signaled because no present consumes
        // it.
        recreate_pending_ = true;
        return {};
    }

    ++present_count_;
    VkPresentInfoKHR present_info{};
    present_info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present_info.waitSemaphoreCount = 1;
    present_info.pWaitSemaphores = &render_finished_[image_index];
    present_info.swapchainCount = 1;
    present_info.pSwapchains = &swapchain_;
    present_info.pImageIndices = &image_index;

    result = vkQueuePresentKHR(present_queue_, &present_info);
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) {
        recreate_pending_ = true;
        return {};
    }
    if (result != VK_SUCCESS) {
        // Submission succeeded; the frame's fence will be signaled once the
        // GPU work completes. Only the swapchain needs to be rebuilt.
        recreate_pending_ = true;
        return VulkanContextHelpers::vulkanError("vkQueuePresentKHR", result);
    }
    return {};
}

}  // namespace loom::detail
