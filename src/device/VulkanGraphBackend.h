#pragma once

#include <loom/internal/RenderGraphBackend.h>

#include <vulkan/vulkan.h>

#include <unordered_map>

namespace loom::detail {

class VulkanContext;

class VulkanGraphBackend final : public RenderGraphBackend {
public:
    explicit VulkanGraphBackend(VulkanContext& context) noexcept;
    ~VulkanGraphBackend() override;

    VulkanGraphBackend(const VulkanGraphBackend&) = delete;
    VulkanGraphBackend& operator=(const VulkanGraphBackend&) = delete;

    bool createTexture(const void* token, const TextureDesc& desc) override;
    bool createDepth(const void* token, const DepthDesc& desc) override;
    bool createBuffer(const void* token, const BufferDesc& desc) override;
    void destroyTexture(const void* token) noexcept override;
    void destroyBuffer(const void* token) noexcept override;

    void transition(CommandBuffer& command_buffer, const void* token,
                    bool is_buffer, GraphResourceUsage from,
                    GraphResourceUsage to) override;

private:
    struct TextureData {
        VkImage        image = VK_NULL_HANDLE;
        VkImageView    view = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageLayout  layout = VK_IMAGE_LAYOUT_UNDEFINED;
        VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
        bool           depth = false;
    };

    struct BufferData {
        VkBuffer       buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkDeviceSize   size = 0;
    };

    static VkFormat toVulkanFormat(TextureFormat format) noexcept;
    static VkFormat toVulkanFormat(DepthFormat format) noexcept;
    static uint32_t findMemoryType(VkPhysicalDevice physical_device,
                                   uint32_t type_bits,
                                   VkMemoryPropertyFlags properties);

    void destroyTextureData(TextureData& data) noexcept;
    void destroyBufferData(BufferData& data) noexcept;

    VulkanContext& context_;
    std::unordered_map<const void*, TextureData> textures_;
    std::unordered_map<const void*, BufferData> buffers_;
};

}  // namespace loom::detail
