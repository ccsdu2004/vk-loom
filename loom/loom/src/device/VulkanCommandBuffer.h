#pragma once

#include <loom/CommandBuffer.h>
#include <loom/Material.h>

#include <vulkan/vulkan.h>

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace loom::detail {

class VulkanPipelineCache;
struct MaterialGpuData;

// Resolved descriptor data for one bind. Stored separately from the snapshot so
// the pointers written into VkDescriptorImageInfo/BufferInfo stay stable.
struct ResolvedBinding {
    uint32_t                  binding = 0;
    VkDescriptorType          type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    std::vector<VkDescriptorImageInfo> images;
    VkDescriptorBufferInfo    buffer{};
    VkBufferView              texel = VK_NULL_HANDLE;
};

class VulkanCommandBuffer final : public CommandBuffer,
                                  public ComputeCommands,
                                  public IndirectDrawCommands,
                                  public QueryCommands,
                                  public SecondaryCommands {
public:
    VulkanCommandBuffer(
        VkCommandBuffer command_buffer, VkDevice device,
        VulkanPipelineCache* pipeline_cache = nullptr,
        PFN_vkCmdPushDescriptorSetKHR push_descriptor_set = nullptr,
        uint32_t frame_slot = 0) noexcept;

    // Rebinds a pooled wrapper to a new native command buffer without
    // releasing the descriptor/push-constant scratch storage.
    void reset(VkCommandBuffer command_buffer, VkDevice device,
               VulkanPipelineCache* pipeline_cache,
               PFN_vkCmdPushDescriptorSetKHR push_descriptor_set,
               uint32_t frame_slot) noexcept;

    void bindVertexBuffer(uint32_t binding, BufferHandle buffer,
                          uint64_t offset = 0) override;
    void bindIndexBuffer(BufferHandle buffer, uint64_t offset = 0) override;
    void bindInstanceBuffer(uint32_t binding, BufferHandle buffer,
                            uint64_t offset = 0) override;

    void bindMaterial(MaterialHandle material) override;
    void bindMaterial(MaterialHandle material,
                      const VertexLayout& layout) override;
    void bindComputeMaterial(MaterialHandle material) override;
    void dispatch(uint32_t group_count_x, uint32_t group_count_y = 1,
                  uint32_t group_count_z = 1) override;

    void draw(uint32_t vertex_count, uint32_t instance_count = 1,
              uint32_t first_vertex = 0,
              uint32_t first_instance = 0) override;
    void drawIndexed(uint32_t index_count, uint32_t instance_count = 1,
                     uint32_t first_index = 0, int32_t vertex_offset = 0,
                     uint32_t first_instance = 0) override;
    void drawIndexedIndirect(BufferHandle buffer, uint64_t offset,
                             uint32_t draw_count, uint32_t stride) override;
    void drawIndirect(BufferHandle buffer, uint64_t offset,
                      uint32_t draw_count, uint32_t stride) override;
    void executeCommands(RecordedCommandsHandle commands) override;

    void resetQueryPool(QueryPoolHandle pool, uint32_t first = 0,
                        uint32_t count = 0) override;
    void beginQuery(QueryPoolHandle pool, uint32_t index) override;
    void endQuery(QueryPoolHandle pool) override;

    void setViewport(const Viewport& viewport) override;
    void setViewports(std::span<const Viewport> viewports) override;
    void setScissor(const Rect2D& scissor) override;
    void setStencilReference(uint32_t reference) override;
    void setScissors(std::span<const Rect2D> scissors) override;

    void debugMarkerBegin(const char* name, glm::vec4 color) override;
    void debugMarkerEnd() override;

    EscapeHatch escapeHatch() noexcept override;

    CommandCapability capabilities() const noexcept override {
        return CommandCapability::Compute | CommandCapability::IndirectDraw |
               CommandCapability::Query | CommandCapability::Secondary;
    }

    ComputeCommands* computeCommands() noexcept override { return this; }
    IndirectDrawCommands* indirectDrawCommands() noexcept override {
        return this;
    }
    QueryCommands* queryCommands() noexcept override { return this; }
    SecondaryCommands* secondaryCommands() noexcept override { return this; }

    void setRenderingActive(bool active) noexcept { rendering_active_ = active; }
    void setDepthAttachment(bool present, VkFormat format) noexcept {
        depth_attachment_ = present;
        depth_format_ = format;
    }
    void setColorAttachmentFormat(VkFormat format) noexcept {
        color_attachment_formats_.clear();
        if (format != VK_FORMAT_UNDEFINED) {
            color_attachment_formats_.push_back(format);
        }
    }
    void setColorAttachmentFormats(std::span<const VkFormat> formats) {
        color_attachment_formats_.assign(formats.begin(), formats.end());
    }
    void setColorAttachmentSampleCount(uint32_t sample_count) noexcept {
        color_sample_count_ = sample_count == 0 ? 1 : sample_count;
    }
    void setActiveRenderPass(VkRenderPass render_pass,
                             uint32_t subpass_index) noexcept {
        active_render_pass_ = render_pass;
        active_subpass_ = subpass_index;
    }

private:
    struct DescriptorWrite {
        VkDescriptorType type;
        uint32_t         binding;
        uint32_t         count;
        uint32_t         first;
    };

    void uploadUniforms(
        const MaterialGpuData& gpu,
        std::span<const Material::BindingSnapshot> bindings, uint32_t slice);
    void dynamicUniformOffsets(const MaterialGpuData& gpu, uint32_t slice,
                               std::vector<uint32_t>& out) const;
    bool pushDescriptors(
        const MaterialGpuData& gpu,
        std::span<const Material::BindingSnapshot> bindings, uint32_t slice,
        VkPipelineBindPoint bind_point);

    VkCommandBuffer      command_buffer_ = VK_NULL_HANDLE;
    VkDevice             device_ = VK_NULL_HANDLE;
    VulkanPipelineCache* pipeline_cache_ = nullptr;
    PFN_vkCmdPushDescriptorSetKHR push_descriptor_set_ = nullptr;
    uint32_t             frame_slot_ = 0;
    bool                 pipeline_bound_ = false;
    bool                 compute_pipeline_bound_ = false;
    bool                 rendering_active_ = false;
    VkQueryPool          active_query_pool_ = VK_NULL_HANDLE;
    uint32_t             active_query_index_ = 0;
    bool                 depth_attachment_ = false;
    VkFormat             depth_format_ = VK_FORMAT_UNDEFINED;
    std::vector<VkFormat> color_attachment_formats_;
    uint32_t             color_sample_count_ = 1;
    VkRenderPass         active_render_pass_ = VK_NULL_HANDLE;
    uint32_t             active_subpass_ = 0;

    // Bound-state tracking so redundant bind calls are skipped within a command
    // buffer (state persists across render passes until changed/reset).
    static constexpr uint32_t kMaxTrackedVertexBindings = 8;
    struct BoundVertexBuffer {
        VkBuffer     buffer = VK_NULL_HANDLE;
        VkDeviceSize offset = 0;
    };
    std::array<BoundVertexBuffer, kMaxTrackedVertexBindings> bound_vertex_{};
    VkBuffer     bound_index_buffer_ = VK_NULL_HANDLE;
    VkDeviceSize bound_index_offset_ = 0;
    VkPipeline   bound_graphics_pipeline_ = VK_NULL_HANDLE;
    VkPipeline   bound_compute_pipeline_ = VK_NULL_HANDLE;
    std::vector<Material::BindingSnapshot> bindings_scratch_;
    std::vector<std::byte>                 push_constants_scratch_;
    std::vector<uint32_t>                  dynamic_offsets_scratch_;
    std::vector<VkDescriptorBufferInfo>    buffer_infos_scratch_;
    std::vector<VkDescriptorImageInfo>     image_infos_scratch_;
    std::vector<VkBufferView>              texel_views_scratch_;
    std::vector<DescriptorWrite>           pending_writes_scratch_;
    std::vector<VkWriteDescriptorSet>      writes_scratch_;
    std::vector<ResolvedBinding>           resolved_scratch_;
    std::vector<uint64_t>                  resolved_key_scratch_;
};

}  // namespace loom::detail
