#include "VulkanGraphBackend.h"

#include "VulkanBarriers.h"
#include "VulkanCommandBuffer.h"
#include "VulkanContext.h"
#include "VulkanConversions.h"
#include "VulkanGraphHelpers.h"
#include "VulkanRenderPass.h"

#include <loom/internal/Buffer.h>
#include <loom/internal/Texture.h>

#include <algorithm>
#include <cstdio>

namespace loom::detail {

void VulkanGraphBackend::transition(CommandBuffer& command_buffer,
                                    const void* token, bool is_buffer,
                                    GraphResourceUsage from,
                                    GraphResourceUsage to) {
    EscapeHatch escape = command_buffer.escapeHatch();
    auto native = reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
    if (native == VK_NULL_HANDLE) {
        return;
    }

    // planBarriers() seeds its state from lastUsage(), so the backend's
    // tracked state is authoritative and stays in sync with the plan.
    const VkPipelineStageFlags destination_stage = GraphVulkanHelpers::stagesFor(to);

    if (is_buffer) {
        auto found = buffers_.find(token);
        if (found == buffers_.end()) {
            return;
        }
        BufferData& data = found->second;
        const GraphResourceUsage effective_from = data.last_usage;
        const VkBufferMemoryBarrier barrier = bufferMemoryBarrier(
            data.allocation.buffer, GraphVulkanHelpers::accessFor(effective_from, false),
            GraphVulkanHelpers::accessFor(to, false));
        vkCmdPipelineBarrier(native, GraphVulkanHelpers::stagesFor(effective_from),
                             destination_stage, 0, 0, nullptr, 1, &barrier, 0,
                             nullptr);
        data.last_usage = to;
        return;
    }

    auto found = textures_.find(token);
    if (found == textures_.end()) {
        return;
    }
    TextureData& data = found->second;
    const GraphResourceUsage effective_from = data.last_usage;

    const VkImageMemoryBarrier barrier = imageMemoryBarrier(
        data.allocation.image, data.layout, GraphVulkanHelpers::layoutFor(to, data.aspect),
        GraphVulkanHelpers::accessFor(effective_from, data.depth), GraphVulkanHelpers::accessFor(to, data.depth),
        data.aspect, 0, VK_REMAINING_MIP_LEVELS, 0,
        VK_REMAINING_ARRAY_LAYERS);

    vkCmdPipelineBarrier(native, GraphVulkanHelpers::stagesFor(effective_from), destination_stage,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);
    data.layout = barrier.newLayout;
    data.last_usage = to;
    if (token != nullptr) {
        static_cast<Texture*>(const_cast<void*>(token))
            ->setImageLayout(static_cast<uint32_t>(barrier.newLayout));
    }
}

GraphResourceUsage VulkanGraphBackend::lastUsage(const void* token,
                                                 bool is_buffer) const {
    if (is_buffer) {
        const auto found = buffers_.find(token);
        return found == buffers_.end() ? GraphResourceUsage::Undefined
                                       : found->second.last_usage;
    }
    const auto found = textures_.find(token);
    return found == textures_.end() ? GraphResourceUsage::Undefined
                                    : found->second.last_usage;
}

void VulkanGraphBackend::transitionSwapchain(
    CommandBuffer& command_buffer, VkImageLayout new_layout,
    VkAccessFlags src_access, VkPipelineStageFlags src_stage,
    VkPipelineStageFlags dst_stage, VkAccessFlags dst_access) {
    if (swapchain_layouts_.size() != context_.imageCount()) {
        swapchain_layouts_.resize(context_.imageCount(),
                                  VK_IMAGE_LAYOUT_UNDEFINED);
    }
    if (current_image_ >= swapchain_layouts_.size()) {
        return;
    }

    EscapeHatch escape = command_buffer.escapeHatch();
    auto native = reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
    if (native == VK_NULL_HANDLE) {
        return;
    }

    const VkImageMemoryBarrier barrier = imageMemoryBarrier(
        context_.images()[current_image_],
        swapchain_layouts_[current_image_], new_layout, src_access,
        dst_access, VK_IMAGE_ASPECT_COLOR_BIT);

    vkCmdPipelineBarrier(native, src_stage, dst_stage, 0, 0, nullptr, 0,
                         nullptr, 1, &barrier);
    swapchain_layouts_[current_image_] = new_layout;
}

bool VulkanGraphBackend::beginPass(
    CommandBuffer& command_buffer, bool swapchain, const void* color,
    const void* depth, std::span<const void*> input_attachments,
    LoadOp color_load_op, LoadOp depth_load_op,
    const PassResolveInfo* resolve) {
    if (rendering_active_) {
        return false;
    }
    if (swapchain_layouts_.size() != context_.imageCount()) {
        swapchain_layouts_.resize(context_.imageCount(),
                                  VK_IMAGE_LAYOUT_UNDEFINED);
    }
    if (swapchain && current_image_ >= context_.imageCount()) {
        return false;
    }

    VkImageView color_view = VK_NULL_HANDLE;
    VkImageLayout color_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    VkFormat color_format = VK_FORMAT_UNDEFINED;
    uint32_t color_sample_count = 1;
    uint32_t width = context_.extent().width;
    uint32_t height = context_.extent().height;

    if (swapchain) {
        transitionSwapchain(command_buffer,
                            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0,
                            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
        color_view = context_.imageViews()[current_image_];
        color_format = context_.swapchainFormat();
        present_prepared_ = false;
    } else if (color != nullptr) {
        auto found = textures_.find(color);
        if (found != textures_.end()) {
            color_view = found->second.view;
            color_format = found->second.format;
            color_sample_count = found->second.sample_count;
            width = found->second.width;
            height = found->second.height;
            color_layout = found->second.layout;
        }
    }

    VkImageView depth_view = VK_NULL_HANDLE;
    VkImageLayout depth_layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    VkFormat depth_format = VK_FORMAT_UNDEFINED;
    uint32_t depth_sample_count = 1;
    if (depth != nullptr) {
        auto found = textures_.find(depth);
        if (found != textures_.end()) {
            depth_view = found->second.view;
            depth_layout = found->second.layout;
            depth_format = found->second.format;
            depth_sample_count = found->second.sample_count;
            if (color_view == VK_NULL_HANDLE) {
                width = found->second.width;
                height = found->second.height;
            }
        }
    }

    const bool resolve_swapchain = resolve != nullptr && resolve->swapchain;
    VkImageView resolve_view = VK_NULL_HANDLE;
    VkImageLayout resolve_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    if (resolve != nullptr) {
        if (!context_.supportsDynamicRendering()) {
            std::fprintf(stderr,
                         "loom: VulkanGraphBackend: MSAA resolve requires "
                         "dynamic rendering\n");
            return false;
        }
        if (color_view == VK_NULL_HANDLE || color_sample_count <= 1) {
            return false;
        }
        if (depth_view != VK_NULL_HANDLE &&
            depth_sample_count != color_sample_count) {
            return false;
        }
        if (resolve_swapchain) {
            transitionSwapchain(command_buffer,
                                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0,
                                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                                VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
            resolve_view = context_.imageViews()[current_image_];
            resolve_layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            present_prepared_ = false;
        } else {
            auto found = textures_.find(resolve->target);
            if (found == textures_.end() ||
                found->second.view == VK_NULL_HANDLE ||
                found->second.sample_count != 1) {
                return false;
            }
            resolve_view = found->second.view;
            resolve_layout = found->second.layout;
        }
    }

    std::vector<VkImageView> input_views;
    std::vector<VkFormat> input_formats;
    input_views.reserve(input_attachments.size());
    input_formats.reserve(input_attachments.size());
    for (const void* token : input_attachments) {
        auto found = textures_.find(token);
        if (found == textures_.end() ||
            found->second.view == VK_NULL_HANDLE) {
            return false;
        }
        input_views.push_back(found->second.view);
        input_formats.push_back(found->second.format);
        if (color_view == VK_NULL_HANDLE && depth_view == VK_NULL_HANDLE) {
            width = found->second.width;
            height = found->second.height;
        }
    }

    if (color_view == VK_NULL_HANDLE && depth_view == VK_NULL_HANDLE) {
        return false;
    }

    EscapeHatch escape = command_buffer.escapeHatch();
    auto native = reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
    if (native == VK_NULL_HANDLE) {
        return false;
    }

    if (!context_.supportsDynamicRendering()) {
        if (color_sample_count > 1 || depth_sample_count > 1) {
            std::fprintf(stderr,
                         "loom: VulkanGraphBackend: MSAA requires dynamic "
                         "rendering\n");
            return false;
        }
        const bool has_color = color_view != VK_NULL_HANDLE;
        const bool has_depth = depth_view != VK_NULL_HANDLE;
        const VkRenderPass render_pass = getOrCreateRenderPass(
            color_format, depth_format, has_color, has_depth,
            input_formats, GraphVulkanHelpers::toVkLoadOp(color_load_op),
            GraphVulkanHelpers::toVkLoadOp(depth_load_op));
        if (render_pass == VK_NULL_HANDLE) {
            return false;
        }
        const VkFramebuffer framebuffer = getOrCreateFramebuffer(
            render_pass, color_view, depth_view, input_views, width, height);
        if (framebuffer == VK_NULL_HANDLE) {
            return false;
        }

        VkClearValue clear_values[2]{};
        uint32_t clear_count = 0;
        if (has_color) {
            clear_values[clear_count].color = {{0.08f, 0.09f, 0.12f, 1.0f}};
            ++clear_count;
        }
        if (has_depth) {
            clear_values[clear_count].depthStencil.depth = 1.0f;
            clear_values[clear_count].depthStencil.stencil = 0;
            ++clear_count;
        }

        VkRenderPassBeginInfo begin_info{};
        begin_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        begin_info.renderPass = render_pass;
        begin_info.framebuffer = framebuffer;
        begin_info.renderArea.extent = {width, height};
        begin_info.clearValueCount = clear_count;
        begin_info.pClearValues =
            clear_count > 0 ? clear_values : nullptr;
        vkCmdBeginRenderPass(native, &begin_info, VK_SUBPASS_CONTENTS_INLINE);

        if (auto* vk_command_buffer =
                dynamic_cast<VulkanCommandBuffer*>(&command_buffer)) {
            vk_command_buffer->setRenderingActive(true);
            vk_command_buffer->setDepthAttachment(has_depth, depth_format);
            vk_command_buffer->setColorAttachmentFormat(color_format);
            vk_command_buffer->setColorAttachmentSampleCount(
                color_sample_count);
            vk_command_buffer->setActiveRenderPass(render_pass, 0);
        }

        Viewport viewport{};
        viewport.width = static_cast<float>(width);
        viewport.height = static_cast<float>(height);
        viewport.min_depth = 0.0f;
        viewport.max_depth = 1.0f;
        command_buffer.setViewport(viewport);

        Rect2D scissor{};
        scissor.width = width;
        scissor.height = height;
        command_buffer.setScissor(scissor);

        rendering_active_ = true;
        active_is_swapchain_ = swapchain || resolve_swapchain;
        active_uses_legacy_pass_ = true;
        active_render_pass_ = render_pass;
        return true;
    }

    VkRenderingAttachmentInfo color_attachment{};
    color_attachment.sType =
        VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    color_attachment.imageView = color_view;
    color_attachment.imageLayout = color_layout;
    color_attachment.loadOp = GraphVulkanHelpers::toVkLoadOp(color_load_op);
    color_attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color_attachment.clearValue.color = {{0.08f, 0.09f, 0.12f, 1.0f}};
    if (resolve != nullptr) {
        color_attachment.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
        color_attachment.resolveImageView = resolve_view;
        color_attachment.resolveImageLayout = resolve_layout;
    }

    VkRenderingAttachmentInfo depth_attachment{};
    depth_attachment.sType =
        VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    depth_attachment.imageView = depth_view;
    depth_attachment.imageLayout = depth_layout;
    depth_attachment.loadOp = GraphVulkanHelpers::toVkLoadOp(depth_load_op);
    depth_attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depth_attachment.clearValue.depthStencil.depth = 1.0f;
    depth_attachment.clearValue.depthStencil.stencil = 0;

    VkRenderingInfo rendering{};
    rendering.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    rendering.renderArea.extent = {width, height};
    rendering.layerCount = 1;
    if (color_view != VK_NULL_HANDLE) {
        rendering.colorAttachmentCount = 1;
        rendering.pColorAttachments = &color_attachment;
    }
    if (depth_view != VK_NULL_HANDLE) {
        rendering.pDepthAttachment = &depth_attachment;
    }

    context_.cmdBeginRendering()(native, &rendering);
    if (auto* vk_command_buffer =
            dynamic_cast<VulkanCommandBuffer*>(&command_buffer)) {
        vk_command_buffer->setRenderingActive(true);
        vk_command_buffer->setDepthAttachment(depth_view != VK_NULL_HANDLE,
                                              depth_format);
        vk_command_buffer->setColorAttachmentFormat(color_format);
        vk_command_buffer->setColorAttachmentSampleCount(
            color_sample_count);
        vk_command_buffer->setActiveRenderPass(VK_NULL_HANDLE, 0);
    }

    Viewport viewport{};
    viewport.width = static_cast<float>(width);
    viewport.height = static_cast<float>(height);
    viewport.min_depth = 0.0f;
    viewport.max_depth = 1.0f;
    command_buffer.setViewport(viewport);

    Rect2D scissor{};
    scissor.width = width;
    scissor.height = height;
    command_buffer.setScissor(scissor);

    rendering_active_ = true;
    active_is_swapchain_ = swapchain || resolve_swapchain;
    active_uses_legacy_pass_ = false;
    return true;
}

bool VulkanGraphBackend::beginMultiPass(
    CommandBuffer& command_buffer, std::span<const SubpassBeginInfo> subpasses,
    const void* depth_token) {
    if (rendering_active_ || subpasses.empty()) {
        return false;
    }
    if (swapchain_layouts_.size() != context_.imageCount()) {
        swapchain_layouts_.resize(context_.imageCount(),
                                  VK_IMAGE_LAYOUT_UNDEFINED);
    }
    const bool needs_swapchain =
        std::any_of(subpasses.begin(), subpasses.end(),
                    [](const SubpassBeginInfo& info) {
                        return info.swapchain;
                    });
    if (needs_swapchain && current_image_ >= context_.imageCount()) {
        return false;
    }

    EscapeHatch escape = command_buffer.escapeHatch();
    auto native = reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
    if (native == VK_NULL_HANDLE) {
        return false;
    }

    struct ColorAttachment {
        const void*   token = nullptr;
        bool          swapchain = false;
        VkImageView   view = VK_NULL_HANDLE;
        VkFormat      format = VK_FORMAT_UNDEFINED;
        VkAttachmentLoadOp load_op = VK_ATTACHMENT_LOAD_OP_CLEAR;
    };
    std::vector<ColorAttachment> color_attachments;
    std::unordered_map<const void*, uint32_t> color_indices;
    uint32_t swapchain_index = ~0u;
    bool swapchain_transitioned = false;

    auto resolve_color = [&](const void* token, bool swapchain,
                             LoadOp load_op) -> uint32_t {
        if (swapchain) {
            if (swapchain_index == ~0u) {
                if (!swapchain_transitioned) {
                    transitionSwapchain(
                        command_buffer,
                        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0,
                        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
                    swapchain_transitioned = true;
                }
                ColorAttachment attachment;
                attachment.swapchain = true;
                attachment.view = context_.imageViews()[current_image_];
                attachment.format = context_.swapchainFormat();
                attachment.load_op = GraphVulkanHelpers::toVkLoadOp(load_op);
                swapchain_index =
                    static_cast<uint32_t>(color_attachments.size());
                color_attachments.push_back(attachment);
            }
            return swapchain_index;
        }
        if (token == nullptr) {
            return ~0u;
        }
        auto existing = color_indices.find(token);
        if (existing != color_indices.end()) {
            return existing->second;
        }
        auto found = textures_.find(token);
        if (found == textures_.end()) {
            return ~0u;
        }
        ColorAttachment attachment;
        attachment.token = token;
        attachment.view = found->second.view;
        attachment.format = found->second.format;
        attachment.load_op = GraphVulkanHelpers::toVkLoadOp(load_op);
        const uint32_t index =
            static_cast<uint32_t>(color_attachments.size());
        color_attachments.push_back(attachment);
        color_indices[token] = index;
        return index;
    };

    std::vector<std::vector<uint32_t>> subpass_colors;
    subpass_colors.reserve(subpasses.size());
    for (const SubpassBeginInfo& info : subpasses) {
        std::vector<uint32_t> colors;
        if (info.swapchain) {
            colors.push_back(
                resolve_color(nullptr, true, info.color_load_op));
        }
        for (const void* token : info.colors) {
            const uint32_t index =
                resolve_color(token, false, info.color_load_op);
            if (index == ~0u) {
                return false;
            }
            colors.push_back(index);
        }
        if (colors.empty()) {
            return false;
        }
        subpass_colors.push_back(std::move(colors));
    }
    if (color_attachments.empty() && depth_token == nullptr) {
        return false;
    }

    uint32_t width = context_.extent().width;
    uint32_t height = context_.extent().height;
    VkFormat depth_format = VK_FORMAT_UNDEFINED;
    VkImageView depth_view = VK_NULL_HANDLE;
    if (depth_token != nullptr) {
        auto found = textures_.find(depth_token);
        if (found == textures_.end()) {
            return false;
        }
        depth_view = found->second.view;
        depth_format = found->second.format;
        width = found->second.width;
        height = found->second.height;
    }
    for (const ColorAttachment& attachment : color_attachments) {
        if (attachment.token != nullptr) {
            auto found = textures_.find(attachment.token);
            if (found != textures_.end()) {
                width = found->second.width;
                height = found->second.height;
                break;
            }
        }
    }

    struct ExternalInput {
        const void* token = nullptr;
        VkImageView view = VK_NULL_HANDLE;
        VkFormat    format = VK_FORMAT_UNDEFINED;
    };
    std::vector<ExternalInput> external_inputs;
    std::unordered_map<const void*, uint32_t> external_indices;
    const uint32_t first_external_index =
        static_cast<uint32_t>(color_attachments.size()) +
        (depth_view != VK_NULL_HANDLE ? 1u : 0u);

    std::vector<std::vector<uint32_t>> subpass_inputs;
    subpass_inputs.reserve(subpasses.size());
    for (const SubpassBeginInfo& info : subpasses) {
        std::vector<uint32_t> inputs;
        inputs.reserve(info.inputs.size());
        for (const void* token : info.inputs) {
            auto color = color_indices.find(token);
            if (color != color_indices.end()) {
                inputs.push_back(color->second);
                continue;
            }
            auto existing = external_indices.find(token);
            if (existing != external_indices.end()) {
                inputs.push_back(existing->second);
                continue;
            }
            auto found = textures_.find(token);
            if (found == textures_.end()) {
                return false;
            }
            const uint32_t index =
                first_external_index +
                static_cast<uint32_t>(external_inputs.size());
            ExternalInput input;
            input.token = token;
            input.view = found->second.view;
            input.format = found->second.format;
            external_inputs.push_back(input);
            external_indices[token] = index;
            inputs.push_back(index);
        }
        subpass_inputs.push_back(std::move(inputs));
    }

    std::vector<VkAttachmentDescription> attachments;
    attachments.reserve(color_attachments.size() +
                        (depth_view != VK_NULL_HANDLE ? 1u : 0u) +
                        external_inputs.size());
    for (const ColorAttachment& color : color_attachments) {
        VkAttachmentDescription attachment{};
        attachment.format = color.format;
        attachment.samples = VK_SAMPLE_COUNT_1_BIT;
        attachment.loadOp = color.load_op;
        attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        attachment.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        attachments.push_back(attachment);
    }
    if (depth_view != VK_NULL_HANDLE) {
        const bool stencil = hasStencilComponent(depth_format);
        const VkAttachmentLoadOp depth_load =
            GraphVulkanHelpers::toVkLoadOp(subpasses.front().depth_load_op);
        VkAttachmentDescription attachment{};
        attachment.format = depth_format;
        attachment.samples = VK_SAMPLE_COUNT_1_BIT;
        attachment.loadOp = depth_load;
        attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachment.stencilLoadOp =
            stencil ? depth_load : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.stencilStoreOp =
            stencil ? VK_ATTACHMENT_STORE_OP_STORE
                    : VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.initialLayout =
            VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        attachment.finalLayout = attachment.initialLayout;
        attachments.push_back(attachment);
    }
    for (const ExternalInput& input : external_inputs) {
        VkAttachmentDescription attachment{};
        attachment.format = input.format;
        attachment.samples = VK_SAMPLE_COUNT_1_BIT;
        attachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        attachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.initialLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        attachment.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        attachments.push_back(attachment);
    }

    // Attachment order is color -> depth -> external inputs.
    const uint32_t depth_index =
        static_cast<uint32_t>(color_attachments.size());
    std::vector<std::vector<VkAttachmentReference>> color_refs;
    std::vector<std::vector<VkAttachmentReference>> input_refs;
    color_refs.reserve(subpasses.size());
    input_refs.reserve(subpasses.size());
    VkAttachmentReference depth_reference{};
    if (depth_view != VK_NULL_HANDLE) {
        depth_reference.attachment = depth_index;
        depth_reference.layout =
            VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    }
    std::vector<VkSubpassDescription> descriptions;
    descriptions.reserve(subpasses.size());
    for (size_t index = 0; index < subpasses.size(); ++index) {
        std::vector<VkAttachmentReference> colors;
        colors.reserve(subpass_colors[index].size());
        for (uint32_t attachment : subpass_colors[index]) {
            if (attachment == ~0u) {
                continue;
            }
            VkAttachmentReference reference{};
            reference.attachment = attachment;
            reference.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            colors.push_back(reference);
        }
        std::vector<VkAttachmentReference> inputs;
        inputs.reserve(subpass_inputs[index].size());
        for (uint32_t attachment : subpass_inputs[index]) {
            VkAttachmentReference reference{};
            reference.attachment = attachment;
            reference.layout =
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            inputs.push_back(reference);
        }
        color_refs.push_back(std::move(colors));
        input_refs.push_back(std::move(inputs));

        VkSubpassDescription description{};
        description.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        description.colorAttachmentCount =
            static_cast<uint32_t>(color_refs.back().size());
        description.pColorAttachments =
            color_refs.back().empty() ? nullptr : color_refs.back().data();
        description.inputAttachmentCount =
            static_cast<uint32_t>(input_refs.back().size());
        description.pInputAttachments =
            input_refs.back().empty() ? nullptr : input_refs.back().data();
        if (depth_view != VK_NULL_HANDLE) {
            description.pDepthStencilAttachment = &depth_reference;
        }
        descriptions.push_back(description);
    }

    std::vector<VkSubpassDependency> dependencies;
    VkSubpassDependency external{};
    external.srcSubpass = VK_SUBPASS_EXTERNAL;
    external.dstSubpass = 0;
    external.srcStageMask = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    external.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                            VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                            VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    external.srcAccessMask = 0;
    external.dstAccessMask =
        VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
        VK_ACCESS_INPUT_ATTACHMENT_READ_BIT |
        VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies.push_back(external);
    for (uint32_t index = 0; index + 1 < subpasses.size(); ++index) {
        VkSubpassDependency dependency{};
        dependency.srcSubpass = index;
        dependency.dstSubpass = index + 1;
        dependency.srcStageMask =
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
            VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
            VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        dependency.dstStageMask =
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
            VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
            VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        dependency.srcAccessMask =
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        dependency.dstAccessMask =
            VK_ACCESS_INPUT_ATTACHMENT_READ_BIT |
            VK_ACCESS_COLOR_ATTACHMENT_READ_BIT |
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        dependencies.push_back(dependency);
    }

    // Render-pass compatibility depends on formats, load ops and subpass
    // topology, not on the concrete resource tokens. Keeping one cache entry
    // per distinct signature lets multiple multi-subpass passes coexist while a
    // frame is being recorded, instead of destroying an in-use render pass.
    std::vector<uint64_t> pass_key;
    pass_key.reserve(subpasses.size() * 6 + color_attachments.size() * 2 + 4);
    const auto push_key = [&pass_key](uint64_t value) {
        pass_key.push_back(value);
    };
    push_key(color_attachments.size());
    for (const ColorAttachment& color : color_attachments) {
        push_key(static_cast<uint64_t>(color.format));
        push_key(static_cast<uint64_t>(color.load_op));
    }
    push_key(static_cast<uint64_t>(depth_format));
    push_key(static_cast<uint64_t>(
        depth_view != VK_NULL_HANDLE ? GraphVulkanHelpers::toVkLoadOp(subpasses.front().depth_load_op)
                                     : VK_ATTACHMENT_LOAD_OP_CLEAR));
    push_key(subpasses.size());
    for (size_t index = 0; index < subpasses.size(); ++index) {
        const SubpassBeginInfo& info = subpasses[index];
        push_key(info.swapchain ? 1 : 0);
        push_key(static_cast<uint64_t>(info.color_load_op));
        push_key(static_cast<uint64_t>(info.depth_load_op));
        push_key(subpass_colors[index].size());
        for (uint32_t attachment : subpass_colors[index]) {
            push_key(attachment);
        }
        push_key(subpass_inputs[index].size());
        for (uint32_t attachment : subpass_inputs[index]) {
            push_key(attachment);
        }
    }
    push_key(external_inputs.size());
    for (const ExternalInput& input : external_inputs) {
        push_key(static_cast<uint64_t>(input.format));
    }

    VkRenderPass render_pass = VK_NULL_HANDLE;
    auto cached_pass = multi_render_passes_.find(pass_key);
    if (cached_pass != multi_render_passes_.end()) {
        render_pass = cached_pass->second;
    } else {
        VkRenderPassCreateInfo pass_info{};
        pass_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        pass_info.attachmentCount =
            static_cast<uint32_t>(attachments.size());
        pass_info.pAttachments =
            attachments.empty() ? nullptr : attachments.data();
        pass_info.subpassCount =
            static_cast<uint32_t>(descriptions.size());
        pass_info.pSubpasses = descriptions.data();
        pass_info.dependencyCount =
            static_cast<uint32_t>(dependencies.size());
        pass_info.pDependencies = dependencies.data();

        if (vkCreateRenderPass(context_.device(), &pass_info, nullptr,
                               &render_pass) != VK_SUCCESS) {
            return false;
        }
        multi_render_passes_.emplace(std::move(pass_key), render_pass);
    }

    std::vector<VkImageView> framebuffer_attachments;
    framebuffer_attachments.reserve(attachments.size());
    for (const ColorAttachment& color : color_attachments) {
        framebuffer_attachments.push_back(color.view);
    }
    if (depth_view != VK_NULL_HANDLE) {
        framebuffer_attachments.push_back(depth_view);
    }
    for (const ExternalInput& input : external_inputs) {
        framebuffer_attachments.push_back(input.view);
    }

    VkFramebufferCreateInfo framebuffer_info{};
    framebuffer_info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    framebuffer_info.renderPass = render_pass;
    framebuffer_info.attachmentCount =
        static_cast<uint32_t>(framebuffer_attachments.size());
    framebuffer_info.pAttachments = framebuffer_attachments.data();
    framebuffer_info.width = width;
    framebuffer_info.height = height;
    framebuffer_info.layers = 1;

    const MultiFramebufferKey framebuffer_key{
        render_pass, framebuffer_attachments, width, height};
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    const auto cached = multi_framebuffers_.find(framebuffer_key);
    if (cached != multi_framebuffers_.end()) {
        framebuffer = cached->second;
    } else {
        if (vkCreateFramebuffer(context_.device(), &framebuffer_info,
                                nullptr, &framebuffer) != VK_SUCCESS) {
            return false;
        }
        multi_framebuffers_.emplace(framebuffer_key, framebuffer);
    }

    std::vector<VkClearValue> clear_values(attachments.size());
    for (size_t index = 0; index < color_attachments.size(); ++index) {
        clear_values[index].color = {{0.08f, 0.09f, 0.12f, 1.0f}};
    }
    if (depth_view != VK_NULL_HANDLE) {
        clear_values[depth_index].depthStencil.depth = 1.0f;
        clear_values[depth_index].depthStencil.stencil = 0;
    }

    VkRenderPassBeginInfo begin_info{};
    begin_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    begin_info.renderPass = render_pass;
    begin_info.framebuffer = framebuffer;
    begin_info.renderArea.extent = {width, height};
    begin_info.clearValueCount =
        static_cast<uint32_t>(clear_values.size());
    begin_info.pClearValues = clear_values.data();
    vkCmdBeginRenderPass(native, &begin_info, VK_SUBPASS_CONTENTS_INLINE);

    bool has_swapchain = false;
    for (const ColorAttachment& color : color_attachments) {
        has_swapchain = has_swapchain || color.swapchain;
    }

    multi_subpass_color_formats_.clear();
    multi_subpass_color_formats_.reserve(subpass_colors.size());
    for (const std::vector<uint32_t>& indices : subpass_colors) {
        std::vector<VkFormat> formats;
        formats.reserve(indices.size());
        for (uint32_t index : indices) {
            formats.push_back(color_attachments[index].format);
        }
        multi_subpass_color_formats_.push_back(std::move(formats));
    }

    if (auto* vk_command_buffer =
            dynamic_cast<VulkanCommandBuffer*>(&command_buffer)) {
        vk_command_buffer->setRenderingActive(true);
        vk_command_buffer->setDepthAttachment(depth_view != VK_NULL_HANDLE,
                                              depth_format);
        if (!multi_subpass_color_formats_.empty()) {
            vk_command_buffer->setColorAttachmentFormats(
                multi_subpass_color_formats_.front());
        } else {
            vk_command_buffer->setColorAttachmentFormat(VK_FORMAT_UNDEFINED);
        }
        uint32_t color_sample_count = 1;
        if (!color_attachments.empty() &&
            color_attachments.front().token != nullptr) {
            const auto found =
                textures_.find(color_attachments.front().token);
            if (found != textures_.end()) {
                color_sample_count = found->second.sample_count;
            }
        }
        vk_command_buffer->setColorAttachmentSampleCount(color_sample_count);
        vk_command_buffer->setActiveRenderPass(render_pass, 0);
    }

    Viewport viewport{};
    viewport.width = static_cast<float>(width);
    viewport.height = static_cast<float>(height);
    viewport.min_depth = 0.0f;
    viewport.max_depth = 1.0f;
    command_buffer.setViewport(viewport);

    Rect2D scissor{};
    scissor.width = width;
    scissor.height = height;
    command_buffer.setScissor(scissor);

    rendering_active_ = true;
    active_is_swapchain_ = has_swapchain;
    active_uses_legacy_pass_ = true;
    active_render_pass_ = render_pass;
    multi_subpass_render_pass_ = render_pass;
    multi_subpass_framebuffer_ = framebuffer;
    multi_subpass_index_ = 0;
    return true;
}

void VulkanGraphBackend::nextSubpass(CommandBuffer& command_buffer) {
    if (!rendering_active_ || multi_subpass_render_pass_ == VK_NULL_HANDLE) {
        return;
    }
    EscapeHatch escape = command_buffer.escapeHatch();
    auto native = reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
    if (native == VK_NULL_HANDLE) {
        return;
    }
    vkCmdNextSubpass(native, VK_SUBPASS_CONTENTS_INLINE);
    ++multi_subpass_index_;
    if (auto* vk_command_buffer =
            dynamic_cast<VulkanCommandBuffer*>(&command_buffer)) {
        if (multi_subpass_index_ < multi_subpass_color_formats_.size()) {
            vk_command_buffer->setColorAttachmentFormats(
                multi_subpass_color_formats_[multi_subpass_index_]);
        } else {
            vk_command_buffer->setColorAttachmentFormat(VK_FORMAT_UNDEFINED);
        }
        vk_command_buffer->setActiveRenderPass(multi_subpass_render_pass_,
                                               multi_subpass_index_);
    }
}

void VulkanGraphBackend::endPass(CommandBuffer& command_buffer) {
    if (!rendering_active_) {
        return;
    }

    EscapeHatch escape = command_buffer.escapeHatch();
    auto native = reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
    if (native != VK_NULL_HANDLE) {
        if (active_uses_legacy_pass_) {
            vkCmdEndRenderPass(native);
        } else {
            context_.cmdEndRendering()(native);
        }
    }
    if (auto* vk_command_buffer =
            dynamic_cast<VulkanCommandBuffer*>(&command_buffer)) {
        vk_command_buffer->setRenderingActive(false);
        vk_command_buffer->setDepthAttachment(false, VK_FORMAT_UNDEFINED);
        vk_command_buffer->setColorAttachmentFormat(VK_FORMAT_UNDEFINED);
        vk_command_buffer->setActiveRenderPass(VK_NULL_HANDLE, 0);
    }

    multi_subpass_render_pass_ = VK_NULL_HANDLE;
    multi_subpass_framebuffer_ = VK_NULL_HANDLE;
    multi_subpass_index_ = 0;
    multi_subpass_color_formats_.clear();

    active_render_pass_ = VK_NULL_HANDLE;
    rendering_active_ = false;
    active_uses_legacy_pass_ = false;
    if (active_is_swapchain_) {
        transitionSwapchain(
            command_buffer, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
            VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
            VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0);
        present_prepared_ = true;
    }
    active_is_swapchain_ = false;
}

void VulkanGraphBackend::preparePresent(CommandBuffer& command_buffer,
                                        uint32_t image_index) {
    if (image_index != current_image_) {
        current_image_ = image_index;
        present_prepared_ = false;
    }
    if (present_prepared_) {
        return;
    }
    if (swapchain_layouts_.size() != context_.imageCount()) {
        swapchain_layouts_.resize(context_.imageCount(),
                                  VK_IMAGE_LAYOUT_UNDEFINED);
    }
    if (current_image_ >= context_.imageCount()) {
        return;
    }

    transitionSwapchain(command_buffer,
                        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_ACCESS_TRANSFER_WRITE_BIT);

    EscapeHatch escape = command_buffer.escapeHatch();
    auto native = reinterpret_cast<VkCommandBuffer>(escape.command_buffer());
    if (native != VK_NULL_HANDLE) {
        VkClearColorValue clear_color{};
        clear_color.float32[0] = 0.08f;
        clear_color.float32[1] = 0.09f;
        clear_color.float32[2] = 0.12f;
        clear_color.float32[3] = 1.0f;
        VkImageSubresourceRange range{};
        range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        range.baseMipLevel = 0;
        range.levelCount = 1;
        range.baseArrayLayer = 0;
        range.layerCount = 1;
        vkCmdClearColorImage(native, context_.images()[current_image_],
                             VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                             &clear_color, 1, &range);
    }

    transitionSwapchain(command_buffer, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                        VK_ACCESS_TRANSFER_WRITE_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0);
    present_prepared_ = true;
}

void VulkanGraphBackend::onSwapchainRecreated() {
    // Framebuffers reference swapchain image views and must be rebuilt. The
    // format-based multi-subpass render passes remain valid.
    if (context_.device() != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(context_.device());
    }
    destroyFramebuffers();
    destroyMultiFramebuffers();
    swapchain_layouts_.assign(context_.imageCount(),
                              VK_IMAGE_LAYOUT_UNDEFINED);
    current_image_ = 0;
    rendering_active_ = false;
    active_is_swapchain_ = false;
    active_uses_legacy_pass_ = false;
    present_prepared_ = false;
    multi_subpass_color_formats_.clear();

    struct PendingTexture {
        const void* token = nullptr;
        bool        depth = false;
        TextureDesc texture_desc;
        DepthDesc   depth_desc;
    };
    std::vector<PendingTexture> pending;

    for (auto it = textures_.begin(); it != textures_.end();) {
        if (!it->second.follow_swapchain) {
            ++it;
            continue;
        }
        PendingTexture entry;
        entry.token = it->first;
        entry.depth = it->second.depth;
        entry.texture_desc = it->second.texture_desc;
        entry.depth_desc = it->second.depth_desc;
        pending.push_back(entry);
        if (entry.token != nullptr) {
            static_cast<Texture*>(const_cast<void*>(entry.token))
                ->setNativeView(nullptr);
        }
        destroyTextureData(it->second);
        it = textures_.erase(it);
    }

    for (const PendingTexture& entry : pending) {
        const bool created = entry.depth
                                 ? createDepth(entry.token, entry.depth_desc)
                                 : createTexture(entry.token,
                                                 entry.texture_desc);
        if (!created) {
            std::fprintf(stderr,
                         "loom: VulkanGraphBackend: failed to recreate "
                         "swapchain-sized resource after resize\n");
        }
    }
}

void VulkanGraphBackend::setFrameImage(uint32_t image_index) {
    if (image_index != current_image_) {
        current_image_ = image_index;
        present_prepared_ = false;
    }
    if (swapchain_layouts_.size() != context_.imageCount()) {
        swapchain_layouts_.resize(context_.imageCount(),
                                  VK_IMAGE_LAYOUT_UNDEFINED);
    }
}

}  // namespace loom::detail
