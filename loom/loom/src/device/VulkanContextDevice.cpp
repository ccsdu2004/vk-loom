#define GLFW_INCLUDE_NONE
#include "VulkanContext.h"

#include "VulkanContextHelpers.h"
#include "VulkanValidation.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <limits>
#include <string>
#include <utility>

namespace loom::detail {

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

VkSemaphore VulkanContext::acquireSemaphore() {
    {
        std::lock_guard<std::mutex> lock(semaphore_pool_mutex_);
        if (!semaphore_pool_.empty()) {
            VkSemaphore semaphore = semaphore_pool_.back();
            semaphore_pool_.pop_back();
            return semaphore;
        }
    }
    VkSemaphoreCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    VkSemaphore semaphore = VK_NULL_HANDLE;
    if (vkCreateSemaphore(device_, &info, nullptr, &semaphore) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }
    return semaphore;
}

void VulkanContext::releaseSemaphore(VkSemaphore semaphore) noexcept {
    if (semaphore == VK_NULL_HANDLE) {
        return;
    }
    std::lock_guard<std::mutex> lock(semaphore_pool_mutex_);
    semaphore_pool_.push_back(semaphore);
}

void VulkanContext::destroy() noexcept {
    if (device_ != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device_);
    }

    if (staging_scratch_.buffer != VK_NULL_HANDLE) {
        destroyBuffer(staging_scratch_);
        staging_scratch_ = {};
    }

    if (async_staging_.buffer != VK_NULL_HANDLE) {
        destroyBuffer(async_staging_);
        async_staging_ = {};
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

    for (VkSemaphore semaphore : semaphore_pool_) {
        if (semaphore != VK_NULL_HANDLE) {
            vkDestroySemaphore(device_, semaphore, nullptr);
        }
    }
    semaphore_pool_.clear();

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
    async_staging_alignment_ = std::max<uint64_t>(
        4, static_cast<uint64_t>(
               properties.limits.optimalBufferCopyOffsetAlignment));

    VkPhysicalDeviceDepthStencilResolveProperties depth_resolve_properties{};
    depth_resolve_properties.sType =
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEPTH_STENCIL_RESOLVE_PROPERTIES;
    VkPhysicalDeviceProperties2 properties2{};
    properties2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    properties2.pNext = &depth_resolve_properties;
    vkGetPhysicalDeviceProperties2(physical_device_, &properties2);
    supported_depth_resolve_modes_ =
        depth_resolve_properties.supportedDepthResolveModes;
    depth_stencil_resolve_ = supported_depth_resolve_modes_ != 0;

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

}  // namespace loom::detail
