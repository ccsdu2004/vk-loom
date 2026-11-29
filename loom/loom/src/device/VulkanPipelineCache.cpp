#include "VulkanPipelineCache.h"

#include "VulkanConversions.h"

#include "VulkanContext.h"
#include "VulkanRenderPass.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <vector>

namespace loom::detail {
namespace {

VkBlendFactor blendFactor(BlendMode mode, bool destination) noexcept {
    switch (mode) {
        case BlendMode::Opaque:
            return VK_BLEND_FACTOR_ONE;
        case BlendMode::AlphaBlend:
            return destination ? VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA
                               : VK_BLEND_FACTOR_SRC_ALPHA;
        case BlendMode::Additive:
            return VK_BLEND_FACTOR_ONE;
        case BlendMode::PremultipliedAlpha:
            return destination ? VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA
                               : VK_BLEND_FACTOR_ONE;
        case BlendMode::Multiply:
            return destination ? VK_BLEND_FACTOR_ZERO
                               : VK_BLEND_FACTOR_DST_COLOR;
    }
    return VK_BLEND_FACTOR_ONE;
}

VkCompareOp stencilCompare(uint32_t value) noexcept {
    switch (static_cast<CompareOp>(value)) {
        case CompareOp::Never:         return VK_COMPARE_OP_NEVER;
        case CompareOp::Less:          return VK_COMPARE_OP_LESS;
        case CompareOp::Equal:         return VK_COMPARE_OP_EQUAL;
        case CompareOp::LessOrEqual:   return VK_COMPARE_OP_LESS_OR_EQUAL;
        case CompareOp::Greater:       return VK_COMPARE_OP_GREATER;
        case CompareOp::NotEqual:      return VK_COMPARE_OP_NOT_EQUAL;
        case CompareOp::GreaterOrEqual:return VK_COMPARE_OP_GREATER_OR_EQUAL;
        case CompareOp::Always:        return VK_COMPARE_OP_ALWAYS;
    }
    return VK_COMPARE_OP_ALWAYS;
}

VkStencilOp stencilOp(uint32_t value) noexcept {
    switch (static_cast<StencilOp>(value)) {
        case StencilOp::Keep:           return VK_STENCIL_OP_KEEP;
        case StencilOp::Zero:           return VK_STENCIL_OP_ZERO;
        case StencilOp::Replace:        return VK_STENCIL_OP_REPLACE;
        case StencilOp::IncrementClamp: return VK_STENCIL_OP_INCREMENT_AND_CLAMP;
        case StencilOp::DecrementClamp: return VK_STENCIL_OP_DECREMENT_AND_CLAMP;
        case StencilOp::Invert:         return VK_STENCIL_OP_INVERT;
        case StencilOp::IncrementWrap:  return VK_STENCIL_OP_INCREMENT_AND_WRAP;
        case StencilOp::DecrementWrap:  return VK_STENCIL_OP_DECREMENT_AND_WRAP;
    }
    return VK_STENCIL_OP_KEEP;
}
VkShaderModule toModule(void* handle) noexcept {
    return reinterpret_cast<VkShaderModule>(handle);
}

VkPipelineLayout toLayout(void* handle) noexcept {
    return reinterpret_cast<VkPipelineLayout>(handle);
}

}  // namespace

VulkanPipelineCache::VulkanPipelineCache(VulkanContext& context)
    : context_(context) {
    VkPipelineCacheCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
    vkCreatePipelineCache(context_.device(), &create_info, nullptr, &cache_);
}

VulkanPipelineCache::~VulkanPipelineCache() {
    if (context_.device() != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(context_.device());
        for (auto& [hash, entries] : pipelines_) {
            (void)hash;
            for (PipelineEntry& entry : entries) {
                vkDestroyPipeline(context_.device(), entry.pipeline, nullptr);
            }
        }
        pipelines_.clear();
        for (auto& [key, pipeline] : compute_pipelines_) {
            (void)key;
            vkDestroyPipeline(context_.device(), pipeline, nullptr);
        }
        compute_pipelines_.clear();
        for (auto& [key, render_pass] : render_passes_) {
            (void)key;
            vkDestroyRenderPass(context_.device(), render_pass, nullptr);
        }
        render_passes_.clear();
        if (cache_ != VK_NULL_HANDLE) {
            vkDestroyPipelineCache(context_.device(), cache_, nullptr);
        }
    }
}

uint64_t VulkanPipelineCache::hashLayout(const VertexLayout& layout) noexcept {
    uint64_t hash = 1469598103934665603ull;
    auto mix = [&hash](uint64_t value) {
        hash ^= value;
        hash *= 1099511628211ull;
    };

    mix(layout.stride);
    mix(static_cast<uint64_t>(layout.input_rate));
    mix(layout.attributes.size());
    for (const VertexAttribute& attribute : layout.attributes) {
        mix(attribute.location);
        mix(static_cast<uint64_t>(attribute.format));
        mix(attribute.offset);
    }
    return hash;
}

uint64_t VulkanPipelineCache::hashPipelineKey(
    const void* material, uint64_t layout_hash, bool has_depth,
    VkFormat depth_format, std::span<const VkFormat> color_formats,
    VkRenderPass render_pass, uint32_t subpass_index,
    uint32_t sample_count) noexcept {
    uint64_t hash = 1469598103934665603ull;
    auto mix = [&hash](uint64_t value) {
        hash ^= value;
        hash *= 1099511628211ull;
    };

    mix(reinterpret_cast<uintptr_t>(material));
    mix(layout_hash);
    mix(has_depth ? 1u : 0u);
    mix(static_cast<uint64_t>(depth_format));
    mix(color_formats.size());
    for (VkFormat format : color_formats) {
        mix(static_cast<uint64_t>(format));
    }
    mix(reinterpret_cast<uintptr_t>(render_pass));
    mix(subpass_index);
    mix(sample_count);
    return hash;
}

VkPipeline VulkanPipelineCache::createPipeline(
    const MaterialGpuData& material, const VertexLayout& layout,
    bool has_depth, VkFormat depth_format,
    std::span<const VkFormat> color_formats, VkRenderPass render_pass,
    uint32_t subpass_index, uint32_t sample_count) {
    const VkDevice device = context_.device();

    std::vector<VkPipelineShaderStageCreateInfo> stages;
    auto add_stage = [&stages](VkShaderStageFlagBits stage, void* module) {
        if (module == nullptr) {
            return;
        }
        VkPipelineShaderStageCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        info.stage = stage;
        info.module = toModule(module);
        info.pName = "main";
        stages.push_back(info);
    };
    add_stage(VK_SHADER_STAGE_VERTEX_BIT, material.vertex_shader);
    add_stage(VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT,
              material.tessellation_control_shader);
    add_stage(VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT,
              material.tessellation_evaluation_shader);
    add_stage(VK_SHADER_STAGE_GEOMETRY_BIT, material.geometry_shader);
    add_stage(VK_SHADER_STAGE_FRAGMENT_BIT, material.fragment_shader);

    const bool has_tessellation =
        material.tessellation_control_shader != nullptr &&
        material.tessellation_evaluation_shader != nullptr;

    VkVertexInputBindingDescription bindings[2]{};
    uint32_t binding_count = 0;
    if (layout.stride != 0) {
        bindings[binding_count].binding = 0;
        bindings[binding_count].stride = layout.stride;
        bindings[binding_count].inputRate =
            layout.input_rate == VertexInputRate::PerInstance
                ? VK_VERTEX_INPUT_RATE_INSTANCE
                : VK_VERTEX_INPUT_RATE_VERTEX;
        ++binding_count;
    }
    const bool has_instance_layout =
        material.has_instance_layout && material.instance_layout.stride != 0;
    if (has_instance_layout) {
        bindings[binding_count].binding = 1;
        bindings[binding_count].stride = material.instance_layout.stride;
        bindings[binding_count].inputRate = VK_VERTEX_INPUT_RATE_INSTANCE;
        ++binding_count;
    }

    std::vector<VkVertexInputAttributeDescription> attributes;
    attributes.reserve(layout.attributes.size() +
                       material.instance_layout.attributes.size());
    for (const VertexAttribute& attribute : layout.attributes) {
        VkVertexInputAttributeDescription description{};
        description.location = attribute.location;
        description.binding = 0;
        description.format = toVulkanFormat(attribute.format);
        description.offset = attribute.offset;
        attributes.push_back(description);
    }
    if (has_instance_layout) {
        for (const VertexAttribute& attribute :
             material.instance_layout.attributes) {
            VkVertexInputAttributeDescription description{};
            description.location = attribute.location;
            description.binding = 1;
            description.format = toVulkanFormat(attribute.format);
            description.offset = attribute.offset;
            attributes.push_back(description);
        }
    }

    VkPipelineVertexInputStateCreateInfo vertex_input{};
    vertex_input.sType =
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertex_input.vertexBindingDescriptionCount = binding_count;
    vertex_input.pVertexBindingDescriptions =
        binding_count == 0 ? nullptr : bindings;
    vertex_input.vertexAttributeDescriptionCount =
        static_cast<uint32_t>(attributes.size());
    vertex_input.pVertexAttributeDescriptions =
        attributes.empty() ? nullptr : attributes.data();

    VkPipelineInputAssemblyStateCreateInfo input_assembly{};
    input_assembly.sType =
        VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    input_assembly.topology = has_tessellation
                                  ? VK_PRIMITIVE_TOPOLOGY_PATCH_LIST
                                  : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineTessellationStateCreateInfo tessellation{};
    if (has_tessellation) {
        tessellation.sType =
            VK_STRUCTURE_TYPE_PIPELINE_TESSELLATION_STATE_CREATE_INFO;
        tessellation.patchControlPoints =
            material.patch_control_points == 0 ? 3
                                               : material.patch_control_points;
    }

    const uint32_t viewport_count =
        material.viewport_count == 0 ? 1 : material.viewport_count;
    VkPipelineViewportStateCreateInfo viewport_state{};
    viewport_state.sType =
        VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport_state.viewportCount = viewport_count;
    viewport_state.scissorCount = viewport_count;

    VkPipelineRasterizationStateCreateInfo rasterization{};
    rasterization.sType =
        VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterization.polygonMode = toVulkanPolygon(
        static_cast<PolygonMode>(material.polygon_mode));
    rasterization.cullMode = toVulkanCull(
        static_cast<CullMode>(material.cull_mode));
    // Loom's built-in meshes and importers use counter-clockwise front faces
    // in a right-handed Y-up coordinate system. The camera's Vulkan Y flip
    // keeps that winding in framebuffer space.
    rasterization.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rasterization.lineWidth = material.line_width <= 0.0f
                                  ? 1.0f
                                  : material.line_width;

    VkPipelineMultisampleStateCreateInfo multisample{};
    multisample.sType =
        VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisample.rasterizationSamples = toVulkanSampleCount(sample_count);

    VkPipelineDepthStencilStateCreateInfo depth_stencil{};
    depth_stencil.sType =
        VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    if (material.requires_depth) {
        depth_stencil.depthTestEnable =
            material.depth_test ? VK_TRUE : VK_FALSE;
        depth_stencil.depthWriteEnable =
            material.depth_write ? VK_TRUE : VK_FALSE;
        depth_stencil.depthCompareOp = VK_COMPARE_OP_LESS;
    }
    if (material.stencil_enable) {
        depth_stencil.stencilTestEnable = VK_TRUE;
        const auto make_state = [&]() {
            VkStencilOpState state{};
            state.failOp = stencilOp(material.stencil_fail);
            state.passOp = stencilOp(material.stencil_pass);
            state.depthFailOp = stencilOp(material.stencil_depth_fail);
            state.compareOp = stencilCompare(material.stencil_compare);
            state.compareMask = material.stencil_read_mask;
            state.writeMask = material.stencil_write_mask;
            state.reference = 0;
            return state;
        };
        depth_stencil.front = make_state();
        depth_stencil.back = make_state();
    }

    VkPipelineColorBlendAttachmentState blend_attachment{};
    if (material.custom_blend) {
        blend_attachment.blendEnable =
            material.blend_enable ? VK_TRUE : VK_FALSE;
        blend_attachment.srcColorBlendFactor = toVulkanBlendFactor(
            static_cast<BlendFactor>(material.blend_src_color));
        blend_attachment.dstColorBlendFactor = toVulkanBlendFactor(
            static_cast<BlendFactor>(material.blend_dst_color));
        blend_attachment.colorBlendOp = toVulkanBlendOp(
            static_cast<BlendOp>(material.blend_color_op));
        blend_attachment.srcAlphaBlendFactor = toVulkanBlendFactor(
            static_cast<BlendFactor>(material.blend_src_alpha));
        blend_attachment.dstAlphaBlendFactor = toVulkanBlendFactor(
            static_cast<BlendFactor>(material.blend_dst_alpha));
        blend_attachment.alphaBlendOp = toVulkanBlendOp(
            static_cast<BlendOp>(material.blend_alpha_op));
    } else {
        const BlendMode blend_mode =
            static_cast<BlendMode>(material.blend_mode);
        blend_attachment.blendEnable =
            blend_mode == BlendMode::Opaque ? VK_FALSE : VK_TRUE;
        blend_attachment.srcColorBlendFactor =
            blendFactor(blend_mode, false);
        blend_attachment.dstColorBlendFactor =
            blendFactor(blend_mode, true);
        blend_attachment.colorBlendOp = VK_BLEND_OP_ADD;
        blend_attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        blend_attachment.dstAlphaBlendFactor =
            blend_mode == BlendMode::Additive
                ? VK_BLEND_FACTOR_ONE
                : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        blend_attachment.alphaBlendOp = VK_BLEND_OP_ADD;
    }
    blend_attachment.colorWriteMask =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
        VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

    std::vector<VkPipelineColorBlendAttachmentState> color_attachments(
        color_formats.size(), blend_attachment);
    VkPipelineColorBlendStateCreateInfo color_blend{};
    color_blend.sType =
        VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    color_blend.attachmentCount =
        static_cast<uint32_t>(color_attachments.size());
    color_blend.pAttachments = color_attachments.empty()
                                   ? nullptr
                                   : color_attachments.data();

    const VkDynamicState dynamic_states[] = {VK_DYNAMIC_STATE_VIEWPORT,
                                             VK_DYNAMIC_STATE_SCISSOR,
                                             VK_DYNAMIC_STATE_LINE_WIDTH,
                                             VK_DYNAMIC_STATE_STENCIL_REFERENCE};
    VkPipelineDynamicStateCreateInfo dynamic{};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = 4;
    dynamic.pDynamicStates = dynamic_states;

    std::vector<VkFormat> input_formats;
    input_formats.reserve(material.input_attachment_formats.size());
    for (TextureFormat format : material.input_attachment_formats) {
        input_formats.push_back(toVulkanFormat(format));
    }

    const bool has_color = !color_formats.empty();
    VkPipelineRenderingCreateInfo rendering{};
    rendering.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    rendering.colorAttachmentCount =
        static_cast<uint32_t>(color_formats.size());
    rendering.pColorAttachmentFormats =
        has_color ? color_formats.data() : nullptr;
    rendering.depthAttachmentFormat =
        has_depth ? depth_format : VK_FORMAT_UNDEFINED;

    VkGraphicsPipelineCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    create_info.stageCount = static_cast<uint32_t>(stages.size());
    create_info.pStages = stages.data();
    create_info.pVertexInputState = &vertex_input;
    create_info.pInputAssemblyState = &input_assembly;
    create_info.pTessellationState = has_tessellation ? &tessellation : nullptr;
    create_info.pViewportState = &viewport_state;
    create_info.pRasterizationState = &rasterization;
    create_info.pMultisampleState = &multisample;
    create_info.pDepthStencilState = &depth_stencil;
    create_info.pColorBlendState = &color_blend;
    create_info.pDynamicState = &dynamic;
    create_info.layout = toLayout(material.pipeline_layout);

    if (render_pass != VK_NULL_HANDLE) {
        create_info.renderPass = render_pass;
        create_info.subpass = subpass_index;
    } else if (context_.supportsDynamicRendering()) {
        if (!input_formats.empty()) {
            return VK_NULL_HANDLE;
        }
        create_info.pNext = &rendering;
    } else {
        if (color_formats.size() > 1) {
            return VK_NULL_HANDLE;
        }
        const VkFormat color_format =
            color_formats.empty() ? VK_FORMAT_UNDEFINED
                                  : color_formats.front();
        create_info.renderPass = getOrCreateRenderPass(
            color_format, depth_format, has_color, has_depth, input_formats);
        if (create_info.renderPass == VK_NULL_HANDLE) {
            return VK_NULL_HANDLE;
        }
        create_info.subpass = 0;
    }

    VkPipeline pipeline = VK_NULL_HANDLE;
    const VkResult result =
        vkCreateGraphicsPipelines(device, cache_, 1, &create_info, nullptr,
                                  &pipeline);
    if (result != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }
    return pipeline;
}

VkPipeline VulkanPipelineCache::createComputePipeline(
    void* shader_module, void* pipeline_layout) {
    if (shader_module == nullptr || pipeline_layout == nullptr) {
        return VK_NULL_HANDLE;
    }

    VkComputePipelineCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    create_info.stage.sType =
        VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    create_info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    create_info.stage.module = toModule(shader_module);
    create_info.stage.pName = "main";
    create_info.layout = toLayout(pipeline_layout);

    VkPipeline pipeline = VK_NULL_HANDLE;
    const VkResult result = vkCreateComputePipelines(
        context_.device(), cache_, 1, &create_info, nullptr, &pipeline);
    if (result != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }
    return pipeline;
}

VkPipeline VulkanPipelineCache::getOrCreateCompute(void* shader_module,
                                                   void* pipeline_layout) {
    if (context_.device() == VK_NULL_HANDLE || shader_module == nullptr ||
        pipeline_layout == nullptr) {
        return VK_NULL_HANDLE;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    const ComputePipelineKey key{shader_module, pipeline_layout};
    auto found = compute_pipelines_.find(key);
    if (found != compute_pipelines_.end()) {
        return found->second;
    }

    VkPipeline pipeline = createComputePipeline(shader_module, pipeline_layout);
    if (pipeline != VK_NULL_HANDLE) {
        compute_pipelines_.emplace(key, pipeline);
    }
    return pipeline;
}

VkRenderPass VulkanPipelineCache::getOrCreateRenderPass(
    VkFormat color_format, VkFormat depth_format, bool has_color,
    bool has_depth, const std::vector<VkFormat>& input_formats) {
    const RenderPassKey key{color_format, depth_format, has_color, has_depth,
                            input_formats};
    auto found = render_passes_.find(key);
    if (found != render_passes_.end()) {
        return found->second;
    }

    VkRenderPass render_pass = createLegacyRenderPass(
        context_.device(), color_format, depth_format, has_color, has_depth,
        input_formats);
    if (render_pass != VK_NULL_HANDLE) {
        render_passes_.emplace(key, render_pass);
    }
    return render_pass;
}

VkPipeline VulkanPipelineCache::getOrCreate(
    const MaterialGpuData& material, const VertexLayout& layout,
    bool has_depth, VkFormat depth_format,
    std::span<const VkFormat> color_formats, VkRenderPass render_pass,
    uint32_t subpass_index, uint32_t sample_count) {
    if (context_.device() == VK_NULL_HANDLE ||
        material.vertex_shader == nullptr ||
        material.fragment_shader == nullptr ||
        material.pipeline_layout == nullptr) {
        return VK_NULL_HANDLE;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    const uint64_t layout_hash = hashLayout(layout);
    const uint64_t key_hash = hashPipelineKey(
        &material, layout_hash, has_depth, depth_format, color_formats,
        render_pass, subpass_index, sample_count);

    const auto bucket = pipelines_.find(key_hash);
    if (bucket != pipelines_.end()) {
        for (const PipelineEntry& entry : bucket->second) {
            if (entry.material == &material &&
                entry.layout_hash == layout_hash &&
                entry.has_depth == has_depth &&
                entry.depth_format == depth_format &&
                entry.render_pass == render_pass &&
                entry.subpass_index == subpass_index &&
                entry.sample_count == sample_count &&
                entry.color_formats.size() == color_formats.size() &&
                std::equal(entry.color_formats.begin(),
                           entry.color_formats.end(),
                           color_formats.begin())) {
                return entry.pipeline;
            }
        }
    }

    VkPipeline pipeline =
        createPipeline(material, layout, has_depth, depth_format,
                       color_formats, render_pass, subpass_index,
                       sample_count);
    if (pipeline != VK_NULL_HANDLE) {
        PipelineEntry entry;
        entry.material = &material;
        entry.layout_hash = layout_hash;
        entry.has_depth = has_depth;
        entry.depth_format = depth_format;
        entry.render_pass = render_pass;
        entry.subpass_index = subpass_index;
        entry.sample_count = sample_count;
        entry.color_formats.assign(color_formats.begin(),
                                   color_formats.end());
        entry.pipeline = pipeline;
        pipelines_[key_hash].push_back(std::move(entry));
    }
    return pipeline;
}

void VulkanPipelineCache::removeMaterial(const void* material_key) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = pipelines_.begin(); it != pipelines_.end();) {
        std::vector<PipelineEntry>& entries = it->second;
        for (auto entry = entries.begin(); entry != entries.end();) {
            if (entry->material == material_key) {
                if (context_.device() != VK_NULL_HANDLE) {
                    vkDestroyPipeline(context_.device(), entry->pipeline,
                                      nullptr);
                }
                entry = entries.erase(entry);
            } else {
                ++entry;
            }
        }
        if (entries.empty()) {
            it = pipelines_.erase(it);
        } else {
            ++it;
        }
    }
}

size_t VulkanPipelineCache::pipelineCount() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    size_t count = compute_pipelines_.size();
    for (const auto& [hash, entries] : pipelines_) {
        (void)hash;
        count += entries.size();
    }
    return count;
}

size_t VulkanPipelineCache::cacheSize() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (context_.device() == VK_NULL_HANDLE || cache_ == VK_NULL_HANDLE) {
        return 0;
    }
    size_t size = 0;
    if (vkGetPipelineCacheData(context_.device(), cache_, &size, nullptr) !=
        VK_SUCCESS) {
        return 0;
    }
    return size;
}

namespace {

constexpr uint32_t kPipelineCacheMagic = 0x4C504331u;  // "LPC1"
constexpr uint32_t kPipelineCacheVersion = 1;

struct PipelineCacheFileHeader {
    uint32_t magic = kPipelineCacheMagic;
    uint32_t version = kPipelineCacheVersion;
    uint64_t size = 0;
};

}  // namespace

Expected<void, Error> VulkanPipelineCache::saveToFile(
    const std::string& path) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const VkDevice device = context_.device();
    if (device == VK_NULL_HANDLE || cache_ == VK_NULL_HANDLE) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "pipeline cache is not available"};
    }

    size_t size = 0;
    if (vkGetPipelineCacheData(device, cache_, &size, nullptr) != VK_SUCCESS ||
        size == 0) {
        return Error{Error::Code::VulkanCreationFailed,
                     "vkGetPipelineCacheData failed"};
    }
    std::vector<char> data(size);
    if (vkGetPipelineCacheData(device, cache_, &size, data.data()) !=
        VK_SUCCESS) {
        return Error{Error::Code::VulkanCreationFailed,
                     "vkGetPipelineCacheData failed"};
    }

    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "cannot open pipeline cache file for writing: " + path};
    }
    PipelineCacheFileHeader header;
    header.size = size;
    output.write(reinterpret_cast<const char*>(&header), sizeof(header));
    output.write(data.data(), static_cast<std::streamsize>(size));
    if (!output) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "cannot write pipeline cache file: " + path};
    }
    return {};
}

Expected<void, Error> VulkanPipelineCache::loadFromFile(
    const std::string& path) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "cannot open pipeline cache file: " + path};
    }
    const std::streamsize file_size = input.tellg();
    if (file_size <= static_cast<std::streamsize>(
                         sizeof(PipelineCacheFileHeader))) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "pipeline cache file is invalid: " + path};
    }

    input.seekg(0, std::ios::beg);
    PipelineCacheFileHeader header;
    input.read(reinterpret_cast<char*>(&header), sizeof(header));
    if (!input || header.magic != kPipelineCacheMagic ||
        header.version != kPipelineCacheVersion || header.size == 0) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "pipeline cache file header is invalid: " + path};
    }
    const std::streamsize expected =
        static_cast<std::streamsize>(sizeof(header)) +
        static_cast<std::streamsize>(header.size);
    if (file_size != expected) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "pipeline cache file size does not match header: " +
                         path};
    }

    std::vector<char> data(static_cast<size_t>(header.size));
    input.read(data.data(), static_cast<std::streamsize>(header.size));
    if (!input) {
        return Error{Error::Code::InvalidAllocationRequest,
                     "cannot read pipeline cache file: " + path};
    }

    std::lock_guard<std::mutex> lock(mutex_);
    const VkDevice device = context_.device();
    if (device == VK_NULL_HANDLE) {
        return Error{Error::Code::VulkanCreationFailed,
                     "device is not available"};
    }

    VkPipelineCacheCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
    create_info.initialDataSize = data.size();
    create_info.pInitialData = data.data();

    VkPipelineCache loaded = VK_NULL_HANDLE;
    if (vkCreatePipelineCache(device, &create_info, nullptr, &loaded) !=
        VK_SUCCESS) {
        return Error{Error::Code::VulkanCreationFailed,
                     "vkCreatePipelineCache failed for file: " + path};
    }

    if (cache_ != VK_NULL_HANDLE) {
        vkDestroyPipelineCache(device, cache_, nullptr);
    }
    cache_ = loaded;
    return {};
}

}  // namespace loom::detail
