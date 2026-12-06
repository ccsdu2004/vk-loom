#pragma once

#include <loom/Error.h>
#include <loom/policy/AllocatorPolicy.h>
#include <loom/policy/PresentPolicy.h>

#include <vulkan/vulkan.h>

#if defined(LOOM_VMA_FOUND)
#include <vk_mem_alloc.h>
#endif

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <unordered_map>
#include <vector>

namespace loom::detail {

struct BufferAllocation {
    VkBuffer       buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    uint64_t       size = 0;
    void*          mapped = nullptr;
#if defined(LOOM_VMA_FOUND)
    VmaAllocation vma_allocation = VK_NULL_HANDLE;
#endif
};

struct ImageAllocation {
    VkImage        image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
#if defined(LOOM_VMA_FOUND)
    VmaAllocation vma_allocation = VK_NULL_HANDLE;
#endif
};

class VulkanContext {
public:
    static constexpr uint32_t kMaxFramesInFlight = 2;

    static Expected<std::unique_ptr<VulkanContext>, Error> create(
        void* native_window, uint32_t width, uint32_t height,
        const PresentPolicy* present_policy,
        bool force_legacy_render_pass = false);
    static Expected<std::unique_ptr<VulkanContext>, Error> createHeadless(
        uint32_t width, uint32_t height, const PresentPolicy* present_policy,
        bool force_legacy_render_pass = false);
    ~VulkanContext();

    VulkanContext(const VulkanContext&) = delete;
    VulkanContext& operator=(const VulkanContext&) = delete;

    VkInstance instance() const noexcept { return instance_; }
    VkPhysicalDevice physicalDevice() const noexcept { return physical_device_; }
    VkDevice device() const noexcept { return device_; }
    VkSurfaceKHR surface() const noexcept { return surface_; }
    VkQueue graphicsQueue() const noexcept { return graphics_queue_; }
    VkQueue presentQueue() const noexcept { return present_queue_; }
    VkQueue computeQueue() const noexcept { return compute_queue_; }
    VkQueue transferQueue() const noexcept { return transfer_queue_; }
    uint32_t graphicsQueueFamily() const noexcept { return graphics_family_; }
    uint32_t computeQueueFamily() const noexcept { return compute_family_; }
    uint32_t transferQueueFamily() const noexcept { return transfer_family_; }
    bool supportsDedicatedCompute() const noexcept {
        return dedicated_compute_;
    }
    bool supportsDedicatedTransfer() const noexcept {
        return dedicated_transfer_;
    }
    VkFormat swapchainFormat() const noexcept { return swapchain_format_; }
    VkExtent2D extent() const noexcept { return extent_; }
    VkSwapchainKHR swapchain() const noexcept { return swapchain_; }
    const std::vector<VkImage>& images() const noexcept { return images_; }
    const std::vector<VkImageView>& imageViews() const noexcept {
        return image_views_;
    }
    uint32_t imageCount() const noexcept {
        return static_cast<uint32_t>(images_.size());
    }
    VkCommandBuffer commandBuffer(uint32_t slot) const noexcept {
        return slot < command_buffers_.size() ? command_buffers_[slot]
                                              : VK_NULL_HANDLE;
    }
    // Slot of the most recently begun frame; used to select per-frame material
    // state for secondary command buffers recorded outside the main loop.
    uint32_t currentFrameSlot() const noexcept { return current_frame_slot_; }
    bool recreatePending() const noexcept { return recreate_pending_; }
    bool supportsDynamicRendering() const noexcept {
        return dynamic_rendering_;
    }
    bool supportsDepthStencilResolve() const noexcept {
        return depth_stencil_resolve_;
    }
    bool supportsDepthResolveMode(VkResolveModeFlagBits mode) const noexcept {
        return depth_stencil_resolve_ && mode != VK_RESOLVE_MODE_NONE &&
               (supported_depth_resolve_modes_ & mode) != 0;
    }
    bool supportsTimelineSemaphore() const noexcept {
        return timeline_semaphore_;
    }
    bool supportsCompute() const noexcept { return compute_capable_; }
    bool supportsMultiDrawIndirect() const noexcept {
        return multi_draw_indirect_;
    }
    bool supportsDrawIndirectFirstInstance() const noexcept {
        return draw_indirect_first_instance_;
    }
    bool supportsShaderDrawParameters() const noexcept {
        return shader_draw_parameters_;
    }
    bool supportsFillModeNonSolid() const noexcept {
        return fill_mode_non_solid_;
    }
    bool supportsMultiViewport() const noexcept {
        return multi_viewport_;
    }
    bool supportsWideLines() const noexcept { return wide_lines_; }
    bool supportsPipelineStatisticsQuery() const noexcept {
        return pipeline_statistics_query_;
    }
    bool supportsOcclusionQuery() const noexcept { return occlusion_query_; }
    bool supportsPreciseOcclusionQuery() const noexcept {
        return occlusion_query_precise_;
    }
    bool supportsSamplerAnisotropy() const noexcept {
        return sampler_anisotropy_;
    }
    bool supportsPushDescriptors() const noexcept {
        return push_descriptor_;
    }
    bool supportsDescriptorIndexing() const noexcept {
        return descriptor_indexing_;
    }
    bool supportsRuntimeDescriptorArray() const noexcept {
        return runtime_descriptor_array_;
    }
    bool supportsDescriptorUpdateAfterBind() const noexcept {
        return update_after_bind_;
    }
    uint32_t maxViewports() const noexcept { return max_viewports_; }
    uint32_t maxColorAttachments() const noexcept {
        return max_color_attachments_;
    }
    float maxSamplerAnisotropy() const noexcept {
        return max_sampler_anisotropy_;
    }
    float maxLineWidth() const noexcept { return max_line_width_; }
    bool supportsGpuTimestamps() const noexcept {
        return timestamp_pool_ != VK_NULL_HANDLE;
    }
    float lastGpuFrameTimeSeconds() const noexcept {
        return last_gpu_frame_time_seconds_;
    }
    float timestampPeriod() const noexcept { return timestamp_period_; }
    bool supportsGeometryShader() const noexcept { return geometry_shader_; }
    bool supportsTessellationShader() const noexcept {
        return tessellation_shader_;
    }
    bool headless() const noexcept { return headless_; }
#if defined(LOOM_VMA_FOUND)
    VmaAllocator vmaAllocator() const noexcept { return vma_allocator_; }
#endif

    void setAllocatorPolicy(AllocatorPolicy* policy) noexcept {
        allocator_ = policy;
    }
    // Keeps a replaced policy alive while allocations created by it remain in
    // policy_buffers_ / policy_images_.
    void retireAllocatorPolicy(std::unique_ptr<AllocatorPolicy> policy) {
        if (policy != nullptr) {
            retired_allocators_.push_back(std::move(policy));
        }
    }
    size_t policyAllocationCount() const noexcept {
        return policy_buffers_.size() + policy_images_.size();
    }
    PFN_vkCmdBeginRenderingKHR cmdBeginRendering() const noexcept {
        return begin_rendering_;
    }
    PFN_vkCmdEndRenderingKHR cmdEndRendering() const noexcept {
        return end_rendering_;
    }
    PFN_vkCmdPushDescriptorSetKHR cmdPushDescriptorSet() const noexcept {
        return push_descriptor_set_;
    }

    Expected<void, Error> recreate(uint32_t width, uint32_t height,
                                   bool* recreated = nullptr);
    void setPresentPolicy(const PresentPolicy* policy) noexcept {
        present_policy_ = policy;
        if (policy != nullptr) {
            present_mode_ = policy->preferredMode();
        }
    }
    PresentMode presentMode() const noexcept { return present_mode_; }
    PresentMode resolvedPresentMode() const noexcept {
        return resolved_present_mode_;
    }
    void requestRecreate() noexcept { recreate_pending_ = true; }

    Expected<uint32_t, Error> beginFrame(
        uint32_t slot, VkFence wait_fence = VK_NULL_HANDLE,
        VkCommandPool command_pool = VK_NULL_HANDLE,
        VkCommandBuffer command_buffer = VK_NULL_HANDLE);
    Expected<void, Error> endFrame(
        uint32_t slot, uint32_t image_index,
        VkSemaphore signal_timeline = VK_NULL_HANDLE,
        uint64_t signal_value = 0,
        VkFence signal_fence = VK_NULL_HANDLE,
        VkCommandBuffer command_buffer = VK_NULL_HANDLE,
        std::span<const VkSemaphore> extra_waits = {},
        bool* submitted = nullptr, bool present = true);
    uint64_t presentCount() const noexcept { return present_count_; }

    Expected<BufferAllocation, Error> uploadBuffer(
        std::span<const std::byte> data, VkBufferUsageFlags usage);
    Expected<BufferAllocation, Error> createMappedBuffer(
        uint64_t size, VkBufferUsageFlags usage);
    Expected<BufferAllocation, Error> createBuffer(
        uint64_t size, VkBufferUsageFlags usage,
        VkMemoryPropertyFlags memory_properties,
        std::span<const uint32_t> concurrent_families = {});
    void destroyBuffer(BufferAllocation& allocation) noexcept;

    Expected<ImageAllocation, Error> createImage(
        uint32_t width, uint32_t height, uint32_t depth,
        uint32_t mip_levels, uint32_t array_layers, VkFormat format,
        VkImageUsageFlags usage,
        std::span<const uint32_t> concurrent_families = {},
        VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT);
    Expected<void, Error> uploadImage(ImageAllocation& image, uint32_t width,
                                      uint32_t height,
                                      std::span<const std::byte> pixels,
                                      uint32_t array_layers = 1,
                                      uint32_t mip_levels = 1);
    Expected<uint64_t, Error> uploadImageAsync(
        ImageAllocation& image, uint32_t width, uint32_t height,
        std::span<const std::byte> pixels, uint32_t array_layers = 1,
        uint32_t mip_levels = 1,
        VkSemaphore signal_semaphore = VK_NULL_HANDLE);
    // Records and synchronously submits one one-time command buffer.
    Expected<void, Error> immediateSubmit(
        const std::function<void(VkCommandBuffer)>& record);
    void destroyImage(ImageAllocation& allocation) noexcept;
    Expected<void, Error> waitIdle();

    // Submits a recorded command buffer to a dedicated transfer / compute
    // queue (falling back to graphics). Retained buffers stay alive until the
    // returned token is waited on.
    enum class AsyncQueue { Transfer, Compute };
    Expected<uint64_t, Error> submitAsync(
        AsyncQueue queue, const std::function<void(VkCommandBuffer)>& record,
        std::vector<BufferAllocation> retained = {},
        VkSemaphore signal_semaphore = VK_NULL_HANDLE);
    Expected<void, Error> waitAsync(uint64_t token);
    void pollAsync();

    // Pooled binary semaphores for async compute/transfer submissions. Reuse
    // avoids a create/destroy per async operation. Thread-safe.
    VkSemaphore acquireSemaphore();
    void releaseSemaphore(VkSemaphore semaphore) noexcept;

    // Ensures the persistent host-visible staging buffer is at least `size`
    // bytes, growing it if needed. Only used by the blocking upload path, so
    // the buffer can be reused immediately after each upload completes.
    bool ensureStagingScratch(uint64_t size);

    // Copies `data` into the persistent async staging ring (layer-major, with
    // `layer_stride` between layers) and returns the sub-buffer + base offset.
    // Thread-safe: the copy and any grow/wrap happen under the ring lock, so
    // concurrent async uploads never observe a dangling mapping. On wrap it
    // waits for the device to idle before reusing memory, so in-flight
    // transfers never read overwritten ranges.
    bool stageAsyncData(std::span<const std::byte> data, uint32_t layers,
                        uint64_t layer_size, uint64_t layer_stride,
                        VkBuffer& buffer, uint64_t& offset);

private:
    struct PolicyAllocation {
        AllocatorPolicy* policy = nullptr;
        Allocation       allocation;
    };

    VulkanContext() = default;

    Expected<void, Error> createInstance();
    Expected<void, Error> createSurface(void* native_window);
    Expected<void, Error> pickPhysicalDevice();
    Expected<void, Error> createDevice();
    void recordImageUpload(VkCommandBuffer command_buffer,
                           const ImageAllocation& image, VkBuffer staging,
                           uint64_t buffer_offset, uint64_t layer_stride,
                           uint32_t width, uint32_t height, uint32_t layers,
                           uint32_t levels);
    Expected<void, Error> createSwapchain(uint32_t width, uint32_t height);
    Expected<void, Error> createCommandResources();
    Expected<void, Error> createSyncResources();
    void destroySwapchainResources() noexcept;
    // Best-effort recovery after a post-acquire beginFrame failure: clears the
    // acquired image's semaphore and forces a swapchain rebuild.
    void recoverAcquiredImage(uint32_t slot) noexcept;
    // Re-signals a frame fence that was reset but never submitted.
    void recoverFrameSlot(uint32_t slot, VkFence fence) noexcept;
    // The old swapchain is retired once a new one is created. On a later
    // failure, discard the retired swapchain so a fresh recreate can succeed.
    void abandonSwapchainAfterFailure() noexcept;
    void destroy() noexcept;

    uint32_t clampExtent(uint32_t value, uint32_t minimum,
                         uint32_t maximum) const noexcept;
    uint32_t findMemoryType(uint32_t type_bits,
                            VkMemoryPropertyFlags properties) const noexcept;

    VkInstance       instance_ = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT debug_messenger_ = VK_NULL_HANDLE;
    VkSurfaceKHR     surface_ = VK_NULL_HANDLE;
    VkPhysicalDevice physical_device_ = VK_NULL_HANDLE;
    VkDevice         device_ = VK_NULL_HANDLE;
    VkQueue          graphics_queue_ = VK_NULL_HANDLE;
    VkQueue          present_queue_ = VK_NULL_HANDLE;
    VkQueue          compute_queue_ = VK_NULL_HANDLE;
    VkQueue          transfer_queue_ = VK_NULL_HANDLE;
    uint32_t         graphics_family_ = 0;
    uint32_t         present_family_ = 0;
    uint32_t         compute_family_ = 0;
    uint32_t         transfer_family_ = 0;
    bool             dedicated_compute_ = false;
    bool             dedicated_transfer_ = false;

    struct AsyncJob {
        uint64_t                    id = 0;
        VkCommandPool               pool = VK_NULL_HANDLE;
        VkCommandBuffer             command_buffer = VK_NULL_HANDLE;
        VkFence                     fence = VK_NULL_HANDLE;
        std::vector<BufferAllocation> retained;
    };
    std::vector<AsyncJob> async_jobs_;
    uint64_t              next_async_id_ = 1;
    VkCommandPool         async_transfer_pool_ = VK_NULL_HANDLE;
    VkCommandPool         async_compute_pool_ = VK_NULL_HANDLE;

    VkSwapchainKHR           swapchain_ = VK_NULL_HANDLE;
    VkFormat                 swapchain_format_ = VK_FORMAT_UNDEFINED;
    VkColorSpaceKHR          swapchain_color_space_ = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    VkExtent2D               extent_{0, 0};
    std::vector<VkImage>     images_;
    std::vector<VkImageView> image_views_;
    std::vector<VkImageLayout> image_layouts_;

    std::vector<VkCommandPool>   command_pools_;
    std::vector<VkCommandBuffer> command_buffers_;
    std::vector<VkSemaphore>     image_available_;
    std::vector<VkSemaphore>     render_finished_;
    std::vector<VkFence>         in_flight_;
    mutable std::mutex           semaphore_pool_mutex_;
    std::vector<VkSemaphore>     semaphore_pool_;
    std::mutex                   staging_mutex_;
    BufferAllocation             staging_scratch_;
    std::mutex                   async_staging_mutex_;
    BufferAllocation             async_staging_;
    uint64_t                     async_staging_offset_ = 0;
    uint64_t                     async_staging_capacity_ = 0;
    uint64_t                     async_staging_alignment_ = 4;
    // Reused per-submit arrays so endFrame() does not allocate every frame.
    std::vector<VkSemaphore>          submit_wait_semaphores_;
    std::vector<VkPipelineStageFlags> submit_wait_stages_;
    std::vector<uint64_t>             submit_wait_values_;

    VkCommandPool upload_pool_ = VK_NULL_HANDLE;
    VkFence       upload_fence_ = VK_NULL_HANDLE;

    VkQueryPool             timestamp_pool_ = VK_NULL_HANDLE;
    float                   timestamp_period_ = 0.0f;
    float                   last_gpu_frame_time_seconds_ = 0.0f;
    std::array<bool, kMaxFramesInFlight> timestamp_written_{};

    const PresentPolicy* present_policy_ = nullptr;
    PresentMode          present_mode_ = PresentMode::Fifo;
    PresentMode          resolved_present_mode_ = PresentMode::Fifo;
    bool                 headless_ = false;
    uint32_t    width_ = 0;
    uint32_t    height_ = 0;
    uint32_t    current_frame_slot_ = 0;
    bool        recreate_pending_ = false;
    bool        dynamic_rendering_ = false;
    bool        depth_stencil_resolve_ = false;
    VkResolveModeFlags supported_depth_resolve_modes_ = 0;
    bool        prefer_legacy_render_pass_ = false;
    bool        timeline_semaphore_ = false;
    bool        compute_capable_ = false;
    bool        multi_draw_indirect_ = false;
    bool        draw_indirect_first_instance_ = false;
    bool        shader_draw_parameters_ = false;
    bool        fill_mode_non_solid_ = false;
    bool        multi_viewport_ = false;
    bool        wide_lines_ = false;
    bool        pipeline_statistics_query_ = false;
    bool        occlusion_query_ = true;
    bool        occlusion_query_precise_ = false;
    bool        sampler_anisotropy_ = false;
    bool        push_descriptor_ = false;
    bool        descriptor_indexing_ = false;
    bool        runtime_descriptor_array_ = false;
    bool        update_after_bind_ = false;
    PFN_vkCmdPushDescriptorSetKHR push_descriptor_set_ = nullptr;
    uint32_t    max_viewports_ = 1;
    uint32_t    max_color_attachments_ = 1;
    float       max_sampler_anisotropy_ = 1.0f;
    float       max_line_width_ = 1.0f;
    bool        timestamp_supported_ = false;
    uint64_t    present_count_ = 0;
    bool        geometry_shader_ = false;
    bool        tessellation_shader_ = false;
#if defined(LOOM_VMA_FOUND)
    VmaAllocator vma_allocator_ = VK_NULL_HANDLE;
#endif
    AllocatorPolicy* allocator_ = nullptr;
    std::vector<std::unique_ptr<AllocatorPolicy>> retired_allocators_;
    std::unordered_map<VkBuffer, PolicyAllocation> policy_buffers_;
    std::unordered_map<VkImage, PolicyAllocation> policy_images_;
    PFN_vkCmdBeginRenderingKHR begin_rendering_ = nullptr;
    PFN_vkCmdEndRenderingKHR end_rendering_ = nullptr;
};

}  // namespace loom::detail
