#include "VulkanPipelineCache.h"

#include "VulkanContext.h"
#include "VulkanRenderPass.h"

#include <cstring>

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

VkBlendFactor toVulkanBlendFactor(BlendFactor factor) noexcept {
    switch (factor) {
        case BlendFactor::Zero:
            return VK_BLEND_FACTOR_ZERO;
        case BlendFactor::One:
            return VK_BLEND_FACTOR_ONE;
        case BlendFactor::SrcColor:
            return VK_BLEND_FACTOR_SRC_COLOR;
        case BlendFactor::OneMinusSrcColor:
            return VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
        case BlendFactor::DstColor:
            return VK_BLEND_FACTOR_DST_COLOR;
        case BlendFactor::OneMinusDstColor:
            return VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
        case BlendFactor::SrcAlpha:
            return VK_BLEND_FACTOR_SRC_ALPHA;
        case BlendFactor::OneMinusSrcAlpha:
            return VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        case BlendFactor::DstAlpha:
            return VK_BLEND_FACTOR_DST_ALPHA;
        case BlendFactor::OneMinusDstAlpha:
            return VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
        case BlendFactor::ConstantColor:
            return VK_BLEND_FACTOR_CONSTANT_COLOR;
        case BlendFactor::OneMinusConstantColor:
            return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR;
        case BlendFactor::ConstantAlpha:
            return VK_BLEND_FACTOR_CONSTANT_ALPHA;
        case BlendFactor::OneMinusConstantAlpha:
            return VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA;
        case BlendFactor::SrcAlphaSaturate:
            return VK_BLEND_FACTOR_SRC_ALPHA_SATURATE;
    }
    return VK_BLEND_FACTOR_ONE;
}

VkBlendOp toVulkanBlendOp(BlendOp op) noexcept {
    switch (op) {
        case BlendOp::Add:
            return VK_BLEND_OP_ADD;
        case BlendOp::Subtract:
            return VK_BLEND_OP_SUBTRACT;
        case BlendOp::ReverseSubtract:
            return VK_BLEND_OP_REVERSE_SUBTRACT;
        case BlendOp::Min:
            return VK_BLEND_OP_MIN;
        case BlendOp::Max:
            return VK_BLEND_OP_MAX;
    }
    return VK_BLEND_OP_ADD;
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
        for (auto& [key, pipeline] : pipelines_) {
            (void)key;
            vkDestroyPipeline(context_.device(), pipeline, nullptr);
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

VkFormat VulkanPipelineCache::toVulkanFormat(VertexFormat format) noexcept {
    switch (format) {
        case VertexFormat::FLOAT1:
            return VK_FORMAT_R32_SFLOAT;
        case VertexFormat::FLOAT2:
            return VK_FORMAT_R32G32_SFLOAT;
        case VertexFormat::FLOAT3:
            return VK_FORMAT_R32G32B32_SFLOAT;
        case VertexFormat::FLOAT4:
            return VK_FORMAT_R32G32B32A32_SFLOAT;
        case VertexFormat::UNORM8_1:
            return VK_FORMAT_R8_UNORM;
        case VertexFormat::UNORM8_2:
            return VK_FORMAT_R8G8_UNORM;
        case VertexFormat::UNORM8_4:
            return VK_FORMAT_R8G8B8A8_UNORM;
        case VertexFormat::UNORM16_1:
            return VK_FORMAT_R16_UNORM;
        case VertexFormat::UNORM16_2:
            return VK_FORMAT_R16G16_UNORM;
        case VertexFormat::UNORM16_4:
            return VK_FORMAT_R16G16B16A16_UNORM;
        case VertexFormat::SNORM8_1:
            return VK_FORMAT_R8_SNORM;
        case VertexFormat::SNORM8_2:
            return VK_FORMAT_R8G8_SNORM;
        case VertexFormat::SNORM8_4:
            return VK_FORMAT_R8G8B8A8_SNORM;
        case VertexFormat::UINT8_1:
            return VK_FORMAT_R8_UINT;
        case VertexFormat::UINT8_2:
            return VK_FORMAT_R8G8_UINT;
        case VertexFormat::UINT8_4:
            return VK_FORMAT_R8G8B8A8_UINT;
        case VertexFormat::UINT16_1:
            return VK_FORMAT_R16_UINT;
        case VertexFormat::UINT16_2:
            return VK_FORMAT_R16G16_UINT;
        case VertexFormat::UINT16_4:
            return VK_FORMAT_R16G16B16A16_UINT;
        case VertexFormat::UINT32_1:
            return VK_FORMAT_R32_UINT;
        case VertexFormat::UINT32_2:
            return VK_FORMAT_R32G32_UINT;
        case VertexFormat::UINT32_3:
            return VK_FORMAT_R32G32B32_UINT;
        case VertexFormat::UINT32_4:
            return VK_FORMAT_R32G32B32A32_UINT;
        case VertexFormat::UINT10_10_10_2:
            return VK_FORMAT_A2B10G10R10_UINT_PACK32;
    }
    return VK_FORMAT_R32G32B32_SFLOAT;
}

VkFormat toVulkanTextureFormat(TextureFormat format) noexcept {
    switch (format) {
        case TextureFormat::RGBA8_UNORM:
            return VK_FORMAT_R8G8B8A8_UNORM;
        case TextureFormat::RGBA8_SRGB:
            return VK_FORMAT_R8G8B8A8_SRGB;
        case TextureFormat::RGBA16_FLOAT:
            return VK_FORMAT_R16G16B16A16_SFLOAT;
        case TextureFormat::RGBA32_FLOAT:
            return VK_FORMAT_R32G32B32A32_SFLOAT;
        case TextureFormat::R8_UNORM:
            return VK_FORMAT_R8_UNORM;
        case TextureFormat::RG8_UNORM:
            return VK_FORMAT_R8G8_UNORM;
        case TextureFormat::BGRA8_UNORM:
            return VK_FORMAT_B8G8R8A8_UNORM;
        case TextureFormat::BGRA8_SRGB:
            return VK_FORMAT_B8G8R8A8_SRGB;
        case TextureFormat::R16_FLOAT:
            return VK_FORMAT_R16_SFLOAT;
        case TextureFormat::RG16_FLOAT:
            return VK_FORMAT_R16G16_SFLOAT;
    }
    return VK_FORMAT_R8G8B8A8_UNORM;
}

VkPolygonMode toVulkanPolygon(PolygonMode mode) noexcept {
    switch (mode) {
        case PolygonMode::Fill:
            return VK_POLYGON_MODE_FILL;
        case PolygonMode::Line:
            return VK_POLYGON_MODE_LINE;
        case PolygonMode::Point:
            return VK_POLYGON_MODE_POINT;
    }
    return VK_POLYGON_MODE_FILL;
}

VkCullModeFlags VulkanPipelineCache::toVulkanCull(CullMode mode) noexcept {
    switch (mode) {
        case CullMode::None:
            return VK_CULL_MODE_NONE;
        case CullMode::Back:
            return VK_CULL_MODE_BACK_BIT;
        case CullMode::Front:
            return VK_CULL_MODE_FRONT_BIT;
    }
    return VK_CULL_MODE_NONE;
}

VkPipeline VulkanPipelineCache::createPipeline(
    const MaterialGpuData& material, const VertexLayout& layout,
    bool has_depth, VkFormat depth_format, VkFormat color_format,
    VkRenderPass render_pass, uint32_t subpass_index) {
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
    multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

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

    VkPipelineColorBlendAttachmentState color_attachment{};
    if (material.custom_blend) {
        color_attachment.blendEnable =
            material.blend_enable ? VK_TRUE : VK_FALSE;
        color_attachment.srcColorBlendFactor = toVulkanBlendFactor(
            static_cast<BlendFactor>(material.blend_src_color));
        color_attachment.dstColorBlendFactor = toVulkanBlendFactor(
            static_cast<BlendFactor>(material.blend_dst_color));
        color_attachment.colorBlendOp = toVulkanBlendOp(
            static_cast<BlendOp>(material.blend_color_op));
        color_attachment.srcAlphaBlendFactor = toVulkanBlendFactor(
            static_cast<BlendFactor>(material.blend_src_alpha));
        color_attachment.dstAlphaBlendFactor = toVulkanBlendFactor(
            static_cast<BlendFactor>(material.blend_dst_alpha));
        color_attachment.alphaBlendOp = toVulkanBlendOp(
            static_cast<BlendOp>(material.blend_alpha_op));
    } else {
        const BlendMode blend_mode =
            static_cast<BlendMode>(material.blend_mode);
        color_attachment.blendEnable =
            blend_mode == BlendMode::Opaque ? VK_FALSE : VK_TRUE;
        color_attachment.srcColorBlendFactor =
            blendFactor(blend_mode, false);
        color_attachment.dstColorBlendFactor =
            blendFactor(blend_mode, true);
        color_attachment.colorBlendOp = VK_BLEND_OP_ADD;
        color_attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        color_attachment.dstAlphaBlendFactor =
            blend_mode == BlendMode::Additive
                ? VK_BLEND_FACTOR_ONE
                : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        color_attachment.alphaBlendOp = VK_BLEND_OP_ADD;
    }
    color_attachment.colorWriteMask =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
        VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

    VkPipelineColorBlendStateCreateInfo color_blend{};
    color_blend.sType =
        VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    color_blend.attachmentCount = 1;
    color_blend.pAttachments = &color_attachment;

    const VkDynamicState dynamic_states[] = {VK_DYNAMIC_STATE_VIEWPORT,
                                             VK_DYNAMIC_STATE_SCISSOR,
                                             VK_DYNAMIC_STATE_LINE_WIDTH};
    VkPipelineDynamicStateCreateInfo dynamic{};
    dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = 3;
    dynamic.pDynamicStates = dynamic_states;

    std::vector<VkFormat> input_formats;
    input_formats.reserve(material.input_attachment_formats.size());
    for (TextureFormat format : material.input_attachment_formats) {
        input_formats.push_back(toVulkanTextureFormat(format));
    }

    const bool has_color = color_format != VK_FORMAT_UNDEFINED;
    VkPipelineRenderingCreateInfo rendering{};
    rendering.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    rendering.colorAttachmentCount = has_color ? 1u : 0u;
    rendering.pColorAttachmentFormats = has_color ? &color_format : nullptr;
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
    bool has_depth, VkFormat depth_format, VkFormat color_format,
    VkRenderPass render_pass, uint32_t subpass_index) {
    if (context_.device() == VK_NULL_HANDLE ||
        material.vertex_shader == nullptr ||
        material.fragment_shader == nullptr ||
        material.pipeline_layout == nullptr) {
        return VK_NULL_HANDLE;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    const PipelineKey key{&material, hashLayout(layout), has_depth,
                          depth_format, color_format, render_pass,
                          subpass_index};
    auto found = pipelines_.find(key);
    if (found != pipelines_.end()) {
        return found->second;
    }

    VkPipeline pipeline =
        createPipeline(material, layout, has_depth, depth_format,
                       color_format, render_pass, subpass_index);
    if (pipeline != VK_NULL_HANDLE) {
        pipelines_.emplace(key, pipeline);
    }
    return pipeline;
}

void VulkanPipelineCache::removeMaterial(const void* material_key) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (context_.device() != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(context_.device());
    }
    for (auto it = pipelines_.begin(); it != pipelines_.end();) {
        if (std::get<0>(it->first) == material_key) {
            if (context_.device() != VK_NULL_HANDLE) {
                vkDestroyPipeline(context_.device(), it->second, nullptr);
            }
            it = pipelines_.erase(it);
        } else {
            ++it;
        }
    }
}

}  // namespace loom::detail
