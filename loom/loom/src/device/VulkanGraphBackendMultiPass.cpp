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
#include <unordered_map>
#include <vector>

namespace loom::detail {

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
        uint32_t      sample_count = 1;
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
                attachment.sample_count = 1;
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
        attachment.sample_count = std::max(1u, found->second.sample_count);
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
    uint32_t depth_sample_count = 1;
    if (depth_token != nullptr) {
        auto found = textures_.find(depth_token);
        if (found == textures_.end()) {
            return false;
        }
        depth_view = found->second.view;
        depth_format = found->second.format;
        depth_sample_count = std::max(1u, found->second.sample_count);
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

    // Per-subpass resolve attachments (color and depth). Built before external
    // inputs so resolve targets are internal attachments (never duplicated as
    // external sampled inputs) and their indices are stable.
    struct ResolveAttachment {
        VkImageView view = VK_NULL_HANDLE;
        VkFormat    format = VK_FORMAT_UNDEFINED;
        bool        depth = false;
        bool        stencil = false;
    };
    std::vector<ResolveAttachment> resolve_attachments;
    std::unordered_map<const void*, uint32_t> resolve_color_indices;
    std::unordered_map<const void*, uint32_t> resolve_depth_indices;
    const uint32_t resolve_base =
        static_cast<uint32_t>(color_attachments.size()) +
        (depth_view != VK_NULL_HANDLE ? 1u : 0u);
    std::vector<uint32_t> subpass_color_resolve(subpasses.size(), ~0u);
    std::vector<uint32_t> subpass_depth_resolve(subpasses.size(), ~0u);
    std::vector<VkResolveModeFlagBits> subpass_depth_mode(
        subpasses.size(), VK_RESOLVE_MODE_NONE);
    for (size_t index = 0; index < subpasses.size(); ++index) {
        const SubpassBeginInfo& info = subpasses[index];
        if (info.resolve_color != nullptr) {
            auto found = textures_.find(info.resolve_color);
            if (found == textures_.end()) {
                return false;
            }
            auto it = resolve_color_indices.find(info.resolve_color);
            if (it == resolve_color_indices.end()) {
                ResolveAttachment ra;
                ra.view = found->second.view;
                ra.format = found->second.format;
                ra.depth = false;
                const uint32_t attachment_index =
                    resolve_base +
                    static_cast<uint32_t>(resolve_attachments.size());
                resolve_attachments.push_back(ra);
                it = resolve_color_indices
                         .emplace(info.resolve_color, attachment_index)
                         .first;
            }
            subpass_color_resolve[index] = it->second;
        }
        if (info.resolve_depth != nullptr) {
            auto found = textures_.find(info.resolve_depth);
            if (found == textures_.end()) {
                return false;
            }
            auto it = resolve_depth_indices.find(info.resolve_depth);
            if (it == resolve_depth_indices.end()) {
                ResolveAttachment ra;
                ra.view = found->second.view;
                ra.format = found->second.format;
                ra.depth = true;
                ra.stencil = hasStencilComponent(ra.format);
                const uint32_t attachment_index =
                    resolve_base +
                    static_cast<uint32_t>(resolve_attachments.size());
                resolve_attachments.push_back(ra);
                it = resolve_depth_indices
                         .emplace(info.resolve_depth, attachment_index)
                         .first;
            }
            subpass_depth_resolve[index] = it->second;
            subpass_depth_mode[index] =
                toVulkanResolveMode(info.depth_resolve_mode);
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
        (depth_view != VK_NULL_HANDLE ? 1u : 0u) +
        static_cast<uint32_t>(resolve_attachments.size());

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
            auto resolved = resolve_color_indices.find(token);
            if (resolved != resolve_color_indices.end()) {
                inputs.push_back(resolved->second);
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

    std::vector<VkAttachmentDescription2> attachments;
    attachments.reserve(color_attachments.size() +
                        (depth_view != VK_NULL_HANDLE ? 1u : 0u) +
                        external_inputs.size() + resolve_attachments.size());
    for (const ColorAttachment& color : color_attachments) {
        VkAttachmentDescription2 attachment{};
        attachment.sType = VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2;
        attachment.format = color.format;
        attachment.samples = sampleCountFlag(color.sample_count);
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
        VkAttachmentDescription2 attachment{};
        attachment.sType = VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2;
        attachment.format = depth_format;
        attachment.samples = sampleCountFlag(depth_sample_count);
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
    for (const ResolveAttachment& resolve : resolve_attachments) {
        VkAttachmentDescription2 attachment{};
        attachment.sType = VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2;
        attachment.format = resolve.format;
        attachment.samples = VK_SAMPLE_COUNT_1_BIT;
        attachment.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        attachment.stencilStoreOp = resolve.stencil
                                        ? VK_ATTACHMENT_STORE_OP_STORE
                                        : VK_ATTACHMENT_STORE_OP_DONT_CARE;
        attachment.initialLayout =
            resolve.depth ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
                          : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        attachment.finalLayout = attachment.initialLayout;
        attachments.push_back(attachment);
    }
    for (const ExternalInput& input : external_inputs) {
        VkAttachmentDescription2 attachment{};
        attachment.sType = VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2;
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

    // Attachment order is color -> depth -> resolves -> external inputs.
    const uint32_t depth_index =
        static_cast<uint32_t>(color_attachments.size());
    std::vector<std::vector<VkAttachmentReference2>> color_refs;
    std::vector<std::vector<VkAttachmentReference2>> input_refs;
    std::vector<std::vector<VkAttachmentReference2>> resolve_refs(
        subpasses.size());
    std::vector<VkAttachmentReference2> depth_resolve_refs(subpasses.size());
    std::vector<VkSubpassDescriptionDepthStencilResolve> depth_resolve_infos(
        subpasses.size());
    color_refs.reserve(subpasses.size());
    input_refs.reserve(subpasses.size());
    VkAttachmentReference2 depth_reference{};
    depth_reference.sType = VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2;
    if (depth_view != VK_NULL_HANDLE) {
        depth_reference.attachment = depth_index;
        depth_reference.layout =
            VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    }
    std::vector<VkSubpassDescription2> descriptions;
    descriptions.reserve(subpasses.size());
    for (size_t index = 0; index < subpasses.size(); ++index) {
        std::vector<VkAttachmentReference2> colors;
        colors.reserve(subpass_colors[index].size());
        for (uint32_t attachment : subpass_colors[index]) {
            if (attachment == ~0u) {
                continue;
            }
            VkAttachmentReference2 reference{};
            reference.sType = VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2;
            reference.attachment = attachment;
            reference.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            colors.push_back(reference);
        }
        std::vector<VkAttachmentReference2> inputs;
        inputs.reserve(subpass_inputs[index].size());
        for (uint32_t attachment : subpass_inputs[index]) {
            VkAttachmentReference2 reference{};
            reference.sType = VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2;
            reference.attachment = attachment;
            reference.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            reference.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            inputs.push_back(reference);
        }
        color_refs.push_back(std::move(colors));
        input_refs.push_back(std::move(inputs));

        if (subpass_color_resolve[index] != ~0u && !color_refs.back().empty()) {
            resolve_refs[index].resize(color_refs.back().size());
            for (VkAttachmentReference2& ref : resolve_refs[index]) {
                ref.sType = VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2;
                ref.attachment = VK_ATTACHMENT_UNUSED;
                ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            }
            resolve_refs[index].front().attachment =
                subpass_color_resolve[index];
        }

        VkSubpassDescription2 description{};
        description.sType = VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_2;
        description.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        description.colorAttachmentCount =
            static_cast<uint32_t>(color_refs.back().size());
        description.pColorAttachments =
            color_refs.back().empty() ? nullptr : color_refs.back().data();
        description.pResolveAttachments =
            resolve_refs[index].empty() ? nullptr : resolve_refs[index].data();
        description.inputAttachmentCount =
            static_cast<uint32_t>(input_refs.back().size());
        description.pInputAttachments =
            input_refs.back().empty() ? nullptr : input_refs.back().data();
        uint32_t subpass_samples = 0;
        if (!subpass_colors[index].empty()) {
            subpass_samples =
                color_attachments[subpass_colors[index].front()].sample_count;
        }
        // A subpass may only reference the depth attachment when its sample
        // count matches the subpass color attachments (depth-only subpasses
        // always keep it).
        const bool use_depth =
            depth_view != VK_NULL_HANDLE &&
            (subpass_colors[index].empty() ||
             subpass_samples == depth_sample_count);
        if (use_depth) {
            description.pDepthStencilAttachment = &depth_reference;
        }
        if (use_depth && subpass_depth_resolve[index] != ~0u) {
            depth_resolve_refs[index].sType =
                VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2;
            depth_resolve_refs[index].attachment =
                subpass_depth_resolve[index];
            depth_resolve_refs[index].layout =
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
            depth_resolve_infos[index].sType =
                VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_DEPTH_STENCIL_RESOLVE;
            depth_resolve_infos[index].depthResolveMode =
                subpass_depth_mode[index];
            depth_resolve_infos[index].stencilResolveMode =
                VK_RESOLVE_MODE_NONE;
            depth_resolve_infos[index].pDepthStencilResolveAttachment =
                &depth_resolve_refs[index];
            description.pNext = &depth_resolve_infos[index];
        }
        descriptions.push_back(description);
    }

    std::vector<VkSubpassDependency2> dependencies;
    VkSubpassDependency2 external{};
    external.sType = VK_STRUCTURE_TYPE_SUBPASS_DEPENDENCY_2;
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
        VkSubpassDependency2 dependency{};
        dependency.sType = VK_STRUCTURE_TYPE_SUBPASS_DEPENDENCY_2;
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

    // Render-pass compatibility depends on formats, load ops, sample counts,
    // resolve topology and subpass structure, not on concrete resource tokens.
    std::vector<uint64_t> pass_key;
    pass_key.reserve(subpasses.size() * 8 + color_attachments.size() * 3 + 8);
    const auto push_key = [&pass_key](uint64_t value) {
        pass_key.push_back(value);
    };
    push_key(color_attachments.size());
    for (const ColorAttachment& color : color_attachments) {
        push_key(static_cast<uint64_t>(color.format));
        push_key(static_cast<uint64_t>(color.load_op));
        push_key(color.sample_count);
    }
    push_key(static_cast<uint64_t>(depth_format));
    push_key(depth_sample_count);
    push_key(static_cast<uint64_t>(
        depth_view != VK_NULL_HANDLE
            ? GraphVulkanHelpers::toVkLoadOp(subpasses.front().depth_load_op)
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
        push_key(subpass_color_resolve[index] != ~0u ? 1 : 0);
        if (subpass_color_resolve[index] != ~0u) {
            push_key(static_cast<uint64_t>(
                resolve_attachments[subpass_color_resolve[index] - resolve_base]
                    .format));
        }
        push_key(subpass_depth_resolve[index] != ~0u ? 1 : 0);
        if (subpass_depth_resolve[index] != ~0u) {
            push_key(static_cast<uint64_t>(
                resolve_attachments[subpass_depth_resolve[index] - resolve_base]
                    .format));
            push_key(static_cast<uint64_t>(subpass_depth_mode[index]));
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
        VkRenderPassCreateInfo2 pass_info{};
        pass_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO_2;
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

        if (vkCreateRenderPass2(context_.device(), &pass_info, nullptr,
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
    for (const ResolveAttachment& resolve : resolve_attachments) {
        framebuffer_attachments.push_back(resolve.view);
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
    multi_subpass_sample_counts_.clear();
    multi_subpass_sample_counts_.reserve(subpass_colors.size());
    for (const std::vector<uint32_t>& indices : subpass_colors) {
        std::vector<VkFormat> formats;
        formats.reserve(indices.size());
        uint32_t samples = 1;
        for (size_t i = 0; i < indices.size(); ++i) {
            formats.push_back(color_attachments[indices[i]].format);
            if (i == 0) {
                samples = color_attachments[indices[i]].sample_count;
            }
        }
        multi_subpass_color_formats_.push_back(std::move(formats));
        multi_subpass_sample_counts_.push_back(samples);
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
        vk_command_buffer->setColorAttachmentSampleCount(
            multi_subpass_sample_counts_.empty()
                ? 1
                : multi_subpass_sample_counts_.front());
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
        if (multi_subpass_index_ < multi_subpass_sample_counts_.size()) {
            vk_command_buffer->setColorAttachmentSampleCount(
                multi_subpass_sample_counts_[multi_subpass_index_]);
        }
        vk_command_buffer->setActiveRenderPass(multi_subpass_render_pass_,
                                               multi_subpass_index_);
    }
}

}  // namespace loom::detail
