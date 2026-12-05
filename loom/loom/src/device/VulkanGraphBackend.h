#pragma once

#include <loom/internal/RenderGraphBackend.h>

#include "VulkanContext.h"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <map>
#include <span>
#include <tuple>
#include <unordered_map>
#include <vector>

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
    bool importTexture(const void* token) override;
    bool importBuffer(const void* token) override;
    void destroyTexture(const void* token) noexcept override;
    void destroyBuffer(const void* token) noexcept override;

    void transition(CommandBuffer& command_buffer, const void* token,
                    bool is_buffer, GraphResourceUsage from,
                    GraphResourceUsage to) override;
    GraphResourceUsage lastUsage(const void* token,
                                 bool is_buffer) const override;

    bool beginPass(
        CommandBuffer& command_buffer, bool swapchain, const void* color,
        const void* depth, std::span<const void*> input_attachments = {},
        LoadOp color_load_op = LoadOp::Clear,
        LoadOp depth_load_op = LoadOp::Clear,
        const PassResolveInfo* resolve = nullptr) override;
    bool beginMultiPass(CommandBuffer& command_buffer,
                        std::span<const SubpassBeginInfo> subpasses,
                        const void* depth) override;
    void nextSubpass(CommandBuffer& command_buffer) override;
    void endPass(CommandBuffer& command_buffer) override;
    void preparePresent(CommandBuffer& command_buffer,
                        uint32_t image_index) override;
    void onSwapchainRecreated() override;
    void setFrameImage(uint32_t image_index) override;

private:
    struct TextureData {
        ImageAllocation    allocation;
        VkImageView        view = VK_NULL_HANDLE;
        VkImageLayout      layout = VK_IMAGE_LAYOUT_UNDEFINED;
        VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
        VkFormat           format = VK_FORMAT_UNDEFINED;
        uint32_t           width = 0;
        uint32_t           height = 0;
        uint32_t           sample_count = 1;
        bool               depth = false;
        bool               follow_swapchain = false;
        bool               imported = false;
        TextureDesc        texture_desc;
        DepthDesc          depth_desc;
        GraphResourceUsage last_usage = GraphResourceUsage::Undefined;
    };

    struct BufferData {
        BufferAllocation   allocation;
        bool               imported = false;
        GraphResourceUsage last_usage = GraphResourceUsage::Undefined;
    };

    void destroyTextureData(TextureData& data) noexcept;
    void destroyBufferData(BufferData& data) noexcept;
    void destroyFramebuffers() noexcept;
    void destroyMultiFramebuffers() noexcept;
    VkRenderPass getOrCreateRenderPass(
        VkFormat color_format, VkFormat depth_format, bool has_color,
        bool has_depth, const std::vector<VkFormat>& input_formats,
        VkAttachmentLoadOp color_load_op, VkAttachmentLoadOp depth_load_op,
        uint32_t color_samples, uint32_t depth_samples,
        VkFormat color_resolve_format, VkFormat depth_resolve_format,
        VkResolveModeFlagBits depth_resolve_mode);
    VkFramebuffer getOrCreateFramebuffer(
        VkRenderPass render_pass, VkImageView color_view,
        VkImageView color_resolve_view, VkImageView depth_view,
        VkImageView depth_resolve_view,
        const std::vector<VkImageView>& input_views, uint32_t width,
        uint32_t height);
    void transitionSwapchain(CommandBuffer& command_buffer,
                             VkImageLayout new_layout, VkAccessFlags src_access,
                             VkPipelineStageFlags src_stage,
                             VkPipelineStageFlags dst_stage,
                             VkAccessFlags dst_access);

    using RenderPassKey =
        std::tuple<VkFormat, VkFormat, bool, bool, std::vector<VkFormat>,
                   VkAttachmentLoadOp, VkAttachmentLoadOp, uint32_t, uint32_t,
                   VkFormat, VkFormat, VkResolveModeFlagBits>;
    using FramebufferKey =
        std::tuple<VkImageView, VkImageView, VkImageView, VkImageView,
                   VkRenderPass, std::vector<VkImageView>>;
    using MultiFramebufferKey =
        std::tuple<VkRenderPass, std::vector<VkImageView>, uint32_t,
                   uint32_t>;

    VulkanContext& context_;
    std::unordered_map<const void*, TextureData> textures_;
    std::unordered_map<const void*, BufferData> buffers_;
    std::map<RenderPassKey, VkRenderPass> render_passes_;
    std::map<FramebufferKey, VkFramebuffer> framebuffers_;
    std::map<MultiFramebufferKey, VkFramebuffer> multi_framebuffers_;
    VkRenderPass active_render_pass_ = VK_NULL_HANDLE;
    VkRenderPass multi_subpass_render_pass_ = VK_NULL_HANDLE;
    VkFramebuffer multi_subpass_framebuffer_ = VK_NULL_HANDLE;
    uint32_t     multi_subpass_index_ = 0;
    std::vector<std::vector<VkFormat>> multi_subpass_color_formats_;
    std::vector<uint32_t> multi_subpass_sample_counts_;
    // Multi-subpass render passes are keyed by format/load-op/topology (not by
    // resource tokens) so distinct passes can coexist within one frame.
    std::map<std::vector<uint64_t>, VkRenderPass> multi_render_passes_;
    std::vector<VkImageLayout> swapchain_layouts_;
    uint32_t current_image_ = 0;
    bool     rendering_active_ = false;
    bool     active_is_swapchain_ = false;
    bool     active_uses_legacy_pass_ = false;
    bool     present_prepared_ = false;
};

}  // namespace loom::detail
