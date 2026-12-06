#include "VulkanMaterial.h"

#include "VulkanConversions.h"

#include "VulkanContext.h"
#include "VulkanMaterialDescriptors.h"
#include "VulkanMaterialHelpers.h"

#include <algorithm>
#include <cstring>
#include <utility>
#include <vector>

namespace loom::detail {
namespace {

constexpr VkShaderStageFlags kGraphicsShaderStages =
    VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT |
    VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT |
    VK_SHADER_STAGE_GEOMETRY_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

struct ExtraShaderModules {
    VkDevice device = VK_NULL_HANDLE;
    std::vector<VkShaderModule> modules;

    ~ExtraShaderModules() {
        if (device == VK_NULL_HANDLE) {
            return;
        }
        for (VkShaderModule module : modules) {
            if (module != VK_NULL_HANDLE) {
                vkDestroyShaderModule(device, module, nullptr);
            }
        }
    }

    void add(VkShaderModule module) {
        if (module != VK_NULL_HANDLE) {
            modules.push_back(module);
        }
    }

    void release() noexcept { modules.clear(); }
};

}  // namespace

void* createVulkanSampler(VulkanContext& context, const SamplerDesc& desc) {
    return reinterpret_cast<void*>(
        VulkanMaterialHelpers::createSampler(context.device(), desc,
                      context.supportsSamplerAnisotropy(),
                      context.maxSamplerAnisotropy()));
}

Expected<MaterialGpuData, Error> createVulkanMaterial(
    VulkanContext& context, const MaterialDesc& desc,
    std::weak_ptr<VulkanContext> lifetime) {
    const VkDevice device = context.device();
    if (device == VK_NULL_HANDLE) {
        return Error{Error::Code::VulkanCreationFailed,
                     "create_material: device is not ready"};
    }

    VkShaderModule vertex_module = VK_NULL_HANDLE;
    VkShaderModule fragment_module = VK_NULL_HANDLE;
    VkShaderModule compute_module = VK_NULL_HANDLE;

    ExtraShaderModules extra_modules{device, {}};
    auto cleanup_base = [&]() {
        if (vertex_module != VK_NULL_HANDLE) {
            vkDestroyShaderModule(device, vertex_module, nullptr);
            vertex_module = VK_NULL_HANDLE;
        }
        if (fragment_module != VK_NULL_HANDLE) {
            vkDestroyShaderModule(device, fragment_module, nullptr);
            fragment_module = VK_NULL_HANDLE;
        }
        if (compute_module != VK_NULL_HANDLE) {
            vkDestroyShaderModule(device, compute_module, nullptr);
            compute_module = VK_NULL_HANDLE;
        }
    };
    auto load_shader = [&](const std::string& path)
        -> Expected<VkShaderModule, Error> {
        auto code = VulkanMaterialHelpers::readSpirv(path);
        if (!code) {
            return code.error();
        }
        return VulkanMaterialHelpers::createShaderModule(device, *code, path);
    };
    auto load_extra = load_shader;

    const bool is_compute = !desc.compute_shader.empty();
    if (!is_compute && !desc.input_attachments.empty() &&
        context.supportsDynamicRendering()) {
        return Error{Error::Code::VulkanCreationFailed,
                     "create_material: input attachments require the legacy "
                     "render pass path (set LOOM_FORCE_LEGACY_RENDER_PASS=1)"};
    }
    const bool use_push_descriptors = desc.push_descriptors;
    if (use_push_descriptors && !context.supportsPushDescriptors()) {
        return Error{Error::Code::VulkanCreationFailed,
                     "create_material: push descriptors are not supported by "
                     "the device"};
    }
    if (is_compute) {
        auto module = load_shader(desc.compute_shader);
        if (!module) {
            return module.error();
        }
        compute_module = *module;
    } else {
        auto module = load_shader(desc.vertex_shader);
        if (!module) {
            return module.error();
        }
        vertex_module = *module;

        auto fragment = load_shader(desc.fragment_shader);
        if (!fragment) {
            cleanup_base();
            return fragment.error();
        }
        fragment_module = *fragment;
    }

    VkShaderModule geometry_module = VK_NULL_HANDLE;
    VkShaderModule tessellation_control_module = VK_NULL_HANDLE;
    VkShaderModule tessellation_evaluation_module = VK_NULL_HANDLE;

    if (!desc.geometry_shader.empty()) {
        if (!context.supportsGeometryShader()) {
            cleanup_base();
            return Error{Error::Code::VulkanCreationFailed,
                         "create_material: geometry shaders are not supported "
                         "by the device"};
        }
        auto module = load_extra(desc.geometry_shader);
        if (!module) {
            cleanup_base();
            return module.error();
        }
        geometry_module = *module;
        extra_modules.add(geometry_module);
    }

    const bool has_tessellation =
        !desc.tessellation_control_shader.empty() ||
        !desc.tessellation_evaluation_shader.empty();
    if (has_tessellation && desc.tessellation_control_shader.empty()) {
        cleanup_base();
        return Error{Error::Code::InvalidMaterialMissingShader,
                     "create_material: tessellation_control_shader is required "
                     "when tessellation_evaluation_shader is set"};
    }
    if (has_tessellation && desc.tessellation_evaluation_shader.empty()) {
        cleanup_base();
        return Error{Error::Code::InvalidMaterialMissingShader,
                     "create_material: tessellation_evaluation_shader is "
                     "required when tessellation_control_shader is set"};
    }
    if (has_tessellation && !context.supportsTessellationShader()) {
        cleanup_base();
        return Error{Error::Code::VulkanCreationFailed,
                     "create_material: tessellation shaders are not supported "
                     "by the device"};
    }
    if (has_tessellation) {
        auto control = load_extra(desc.tessellation_control_shader);
        if (!control) {
            cleanup_base();
            return control.error();
        }
        tessellation_control_module = *control;
        extra_modules.add(tessellation_control_module);

        auto evaluation = load_extra(desc.tessellation_evaluation_shader);
        if (!evaluation) {
            cleanup_base();
            return evaluation.error();
        }
        tessellation_evaluation_module = *evaluation;
        extra_modules.add(tessellation_evaluation_module);
    }

    if (!is_compute) {
        if (desc.polygon_mode != PolygonMode::Fill &&
            !context.supportsFillModeNonSolid()) {
            cleanup_base();
            return Error{Error::Code::VulkanCreationFailed,
                         "create_material: non-solid polygon modes are not "
                         "supported by the device"};
        }
        if (desc.viewport_count > 1 && !context.supportsMultiViewport()) {
            cleanup_base();
            return Error{Error::Code::VulkanCreationFailed,
                         "create_material: multiple viewports are not "
                         "supported by the device"};
        }
        if (desc.viewport_count > context.maxViewports()) {
            cleanup_base();
            return Error{Error::Code::VulkanCreationFailed,
                         "create_material: viewport_count exceeds the device "
                         "limit"};
        }
    }
    const float line_width =
        std::clamp(desc.line_width, 1.0f,
                   context.supportsWideLines() ? context.maxLineWidth()
                                               : 1.0f);

    if (desc.instance_layout.has_value()) {
        const VertexLayout& layout = *desc.instance_layout;
        if (layout.stride == 0 && !layout.attributes.empty()) {
            cleanup_base();
            return Error{Error::Code::InvalidMeshStride,
                         "create_material: instance_layout has attributes but "
                         "zero stride"};
        }
        for (const VertexAttribute& attribute : layout.attributes) {
            if (attribute.offset + formatSize(attribute.format) >
                layout.stride) {
                cleanup_base();
                return Error{Error::Code::InvalidMeshLayout,
                             "create_material: instance attribute exceeds the "
                             "instance layout stride"};
            }
        }
    }

    const VkShaderStageFlags descriptor_stages =
        is_compute ? VK_SHADER_STAGE_COMPUTE_BIT : kGraphicsShaderStages;

    auto descriptor_layout = createMaterialDescriptorLayout(
        context, desc, descriptor_stages, use_push_descriptors);
    if (!descriptor_layout) {
        cleanup_base();
        return descriptor_layout.error();
    }
    const std::vector<VkDescriptorSetLayoutBinding>& bindings =
        descriptor_layout->bindings;
    VkDescriptorSetLayout descriptor_set_layout = descriptor_layout->layout;
    const bool has_update_after_bind = descriptor_layout->has_update_after_bind;

    std::vector<VkPushConstantRange> push_constant_ranges;
    push_constant_ranges.reserve(desc.push_constants.size());
    for (const PushConstantRangeDesc& range : desc.push_constants) {
        VkPushConstantRange vk_range{};
        vk_range.stageFlags =
            descriptor_stages;
        vk_range.offset = range.offset;
        vk_range.size = range.size;
        push_constant_ranges.push_back(vk_range);
    }

    VkPipelineLayoutCreateInfo pipeline_layout_info{};
    pipeline_layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipeline_layout_info.setLayoutCount = 1;
    pipeline_layout_info.pSetLayouts = &descriptor_set_layout;
    pipeline_layout_info.pushConstantRangeCount =
        static_cast<uint32_t>(push_constant_ranges.size());
    pipeline_layout_info.pPushConstantRanges =
        push_constant_ranges.empty() ? nullptr : push_constant_ranges.data();

    VkPipelineLayout pipeline_layout = VK_NULL_HANDLE;
    const VkResult result = vkCreatePipelineLayout(
        device, &pipeline_layout_info, nullptr, &pipeline_layout);
    if (result != VK_SUCCESS) {
        vkDestroyDescriptorSetLayout(device, descriptor_set_layout, nullptr);
        cleanup_base();
        return Error{Error::Code::VulkanCreationFailed,
                     "create_material: vkCreatePipelineLayout failed"};
    }

    VkPhysicalDeviceProperties device_properties{};
    vkGetPhysicalDeviceProperties(context.physicalDevice(),
                                  &device_properties);
    const uint64_t uniform_alignment = std::max<uint64_t>(
        1, device_properties.limits.minUniformBufferOffsetAlignment);

    std::vector<BufferAllocation> uniform_allocations;
    uniform_allocations.reserve(desc.uniform_buffers.size());
    for (const UniformBufferDesc& uniform : desc.uniform_buffers) {
        const uint64_t element_size = uniform.size;
        const uint64_t stride =
            ((element_size + uniform_alignment - 1) / uniform_alignment) *
            uniform_alignment;
        const uint64_t total_size =
            stride * kUniformBufferSlices * kMaterialFrameSlots;
        auto allocation = context.createMappedBuffer(
            total_size, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        if (!allocation) {
            for (BufferAllocation& created : uniform_allocations) {
                context.destroyBuffer(created);
            }
            vkDestroyPipelineLayout(device, pipeline_layout, nullptr);
            vkDestroyDescriptorSetLayout(device, descriptor_set_layout,
                                         nullptr);
            cleanup_base();
            return allocation.error();
        }
        std::memset(allocation->mapped, 0,
                    static_cast<size_t>(allocation->size));
        uniform_allocations.push_back(*allocation);
    }

    auto descriptor_allocation = allocateMaterialDescriptors(
        device, descriptor_set_layout, bindings,
        descriptor_layout->descriptor_pool_sizes, has_update_after_bind,
        use_push_descriptors, uniform_allocations, desc.uniform_buffers);
    if (!descriptor_allocation) {
        for (BufferAllocation& created : uniform_allocations) {
            context.destroyBuffer(created);
        }
        vkDestroyPipelineLayout(device, pipeline_layout, nullptr);
        vkDestroyDescriptorSetLayout(device, descriptor_set_layout, nullptr);
        cleanup_base();
        return descriptor_allocation.error();
    }
    const VkDescriptorPool descriptor_pool = descriptor_allocation->pool;
    const VkDescriptorSet descriptor_set = descriptor_allocation->set;

    std::vector<MaterialSampler> samplers;
    samplers.reserve(desc.image_views.size());
    const auto destroy_samplers = [&]() {
        for (const MaterialSampler& created : samplers) {
            if (created.sampler != nullptr) {
                vkDestroySampler(
                    device, reinterpret_cast<VkSampler>(created.sampler),
                    nullptr);
            }
            if (created.element_samplers) {
                for (void* element : *created.element_samplers) {
                    if (element != nullptr) {
                        vkDestroySampler(
                            device, reinterpret_cast<VkSampler>(element),
                            nullptr);
                    }
                }
            }
        }
    };
    for (const ImageViewDesc& image : desc.image_views) {
        const VkSampler sampler =
            VulkanMaterialHelpers::createSampler(device, image.sampler,
                          context.supportsSamplerAnisotropy(),
                          context.maxSamplerAnisotropy());
        MaterialSampler entry;
        entry.binding = image.binding;
        entry.sampler = reinterpret_cast<void*>(sampler);
        entry.element_samplers =
            std::make_shared<std::vector<void*>>();
        bool failed = sampler == VK_NULL_HANDLE;
        if (!failed) {
            entry.element_samplers->reserve(image.element_samplers.size());
            for (const SamplerDesc& element : image.element_samplers) {
                const VkSampler created =
                    VulkanMaterialHelpers::createSampler(device, element,
                                  context.supportsSamplerAnisotropy(),
                                  context.maxSamplerAnisotropy());
                if (created == VK_NULL_HANDLE) {
                    failed = true;
                    break;
                }
                entry.element_samplers->push_back(
                    reinterpret_cast<void*>(created));
            }
        }
        if (failed) {
            if (entry.sampler != nullptr) {
                vkDestroySampler(device,
                                 reinterpret_cast<VkSampler>(entry.sampler),
                                 nullptr);
            }
            for (void* element : *entry.element_samplers) {
                vkDestroySampler(device,
                                 reinterpret_cast<VkSampler>(element),
                                 nullptr);
            }
            destroy_samplers();
            if (descriptor_pool != VK_NULL_HANDLE) {
                vkDestroyDescriptorPool(device, descriptor_pool, nullptr);
            }
            for (BufferAllocation& created : uniform_allocations) {
                context.destroyBuffer(created);
            }
            vkDestroyPipelineLayout(device, pipeline_layout, nullptr);
            vkDestroyDescriptorSetLayout(device, descriptor_set_layout,
                                         nullptr);
            cleanup_base();
            return Error{Error::Code::VulkanCreationFailed,
                         "create_material: vkCreateSampler failed"};
        }
        samplers.push_back(std::move(entry));
    }

    static_assert(kMaterialFrameSlots == VulkanContext::kMaxFramesInFlight,
                  "material frame slots must match the Vulkan frame ring");

    MaterialGpuData gpu;
    gpu.bind_mutex = std::make_shared<std::mutex>();
    if (descriptor_pool != VK_NULL_HANDLE) {
        gpu.descriptor_pools.push_back(
            MaterialDescriptorPool{reinterpret_cast<void*>(descriptor_pool),
                                   kMaterialDescriptorSetPageSize, 1});
    }
    gpu.descriptor_pool_sizes =
        std::move(descriptor_layout->descriptor_pool_sizes);
    gpu.descriptor_set = reinterpret_cast<void*>(descriptor_set);
    gpu.has_descriptor_bindings = !bindings.empty() && !use_push_descriptors;
    gpu.descriptor_update_after_bind = has_update_after_bind;
    gpu.uniform_slice_cursors =
        std::make_shared<std::array<std::atomic<uint32_t>,
                                    kMaterialFrameSlots>>();
    for (auto& cursor : *gpu.uniform_slice_cursors) {
        cursor.store(0, std::memory_order_relaxed);
    }
    gpu.vertex_shader = reinterpret_cast<void*>(vertex_module);
    gpu.fragment_shader = reinterpret_cast<void*>(fragment_module);
    gpu.compute_shader = reinterpret_cast<void*>(compute_module);
    gpu.geometry_shader = reinterpret_cast<void*>(geometry_module);
    gpu.tessellation_control_shader =
        reinterpret_cast<void*>(tessellation_control_module);
    gpu.tessellation_evaluation_shader =
        reinterpret_cast<void*>(tessellation_evaluation_module);
    gpu.patch_control_points = desc.patch_control_points;
    gpu.descriptor_set_layout =
        reinterpret_cast<void*>(descriptor_set_layout);
    gpu.pipeline_layout = reinterpret_cast<void*>(pipeline_layout);
    gpu.samplers = samplers;
    gpu.requires_depth = desc.requires_depth;
    gpu.depth_test = desc.depth_test;
    gpu.depth_write = desc.depth_write;
    if (desc.stencil) {
        gpu.stencil_enable = desc.stencil->enable;
        gpu.stencil_compare = static_cast<uint32_t>(desc.stencil->compare);
        gpu.stencil_fail = static_cast<uint32_t>(desc.stencil->fail);
        gpu.stencil_pass = static_cast<uint32_t>(desc.stencil->pass);
        gpu.stencil_depth_fail = static_cast<uint32_t>(desc.stencil->depth_fail);
        gpu.stencil_read_mask = desc.stencil->read_mask;
        gpu.stencil_write_mask = desc.stencil->write_mask;
    }
    gpu.blend_mode = static_cast<uint32_t>(desc.blend_mode);
    if (desc.blend_state.has_value()) {
        gpu.custom_blend = true;
        gpu.blend_enable = desc.blend_state->enable;
        gpu.blend_src_color =
            static_cast<uint32_t>(desc.blend_state->src_color);
        gpu.blend_dst_color =
            static_cast<uint32_t>(desc.blend_state->dst_color);
        gpu.blend_color_op =
            static_cast<uint32_t>(desc.blend_state->color_op);
        gpu.blend_src_alpha =
            static_cast<uint32_t>(desc.blend_state->src_alpha);
        gpu.blend_dst_alpha =
            static_cast<uint32_t>(desc.blend_state->dst_alpha);
        gpu.blend_alpha_op =
            static_cast<uint32_t>(desc.blend_state->alpha_op);
    }
    gpu.cull_mode = static_cast<uint32_t>(desc.cull_mode);
    gpu.polygon_mode = static_cast<uint32_t>(desc.polygon_mode);
    gpu.line_width = line_width;
    gpu.viewport_count = desc.viewport_count == 0 ? 1 : desc.viewport_count;
    gpu.push_descriptors = use_push_descriptors;
    gpu.input_attachment_formats.reserve(desc.input_attachments.size());
    for (const InputAttachmentDesc& input : desc.input_attachments) {
        gpu.input_attachment_formats.push_back(input.format);
    }
    if (desc.instance_layout.has_value()) {
        gpu.instance_layout = *desc.instance_layout;
        gpu.instance_layout.input_rate = VertexInputRate::PerInstance;
        gpu.has_instance_layout = !gpu.instance_layout.attributes.empty();
    }

    for (size_t index = 0; index < uniform_allocations.size(); ++index) {
        MaterialUniformBuffer uniform;
        uniform.binding = desc.uniform_buffers[index].binding;
        uniform.buffer = reinterpret_cast<void*>(uniform_allocations[index].buffer);
        uniform.memory = reinterpret_cast<void*>(uniform_allocations[index].memory);
        uniform.mapped = uniform_allocations[index].mapped;
#if defined(LOOM_VMA_FOUND)
        uniform.vma_allocation = reinterpret_cast<void*>(
            uniform_allocations[index].vma_allocation);
#endif
        uniform.size = desc.uniform_buffers[index].size;
        uniform.stride =
            ((uniform.size + uniform_alignment - 1) / uniform_alignment) *
            uniform_alignment;
        uniform.total_size = uniform_allocations[index].size;
        gpu.uniform_buffers.push_back(uniform);
    }

    // Dynamic offsets are consumed in binding order. Sort once here so binds
    // do not need to allocate/sort a temporary index list every draw.
    std::sort(gpu.uniform_buffers.begin(), gpu.uniform_buffers.end(),
              [](const MaterialUniformBuffer& lhs,
                 const MaterialUniformBuffer& rhs) {
                  return lhs.binding < rhs.binding;
              });
    gpu.uniform_binding_index.reserve(gpu.uniform_buffers.size());
    for (uint32_t index = 0; index < gpu.uniform_buffers.size(); ++index) {
        gpu.uniform_binding_index.emplace(gpu.uniform_buffers[index].binding,
                                          index);
    }

    gpu.destroy = [lifetime, vertex_shader = gpu.vertex_shader,
                   fragment_shader = gpu.fragment_shader,
                   geometry_shader = gpu.geometry_shader,
                   tessellation_control_shader =
                       gpu.tessellation_control_shader,
                   tessellation_evaluation_shader =
                       gpu.tessellation_evaluation_shader,
                   compute_shader = gpu.compute_shader,
                   descriptor_set_layout = gpu.descriptor_set_layout,
                   pipeline_layout = gpu.pipeline_layout,
                   descriptor_pools = gpu.descriptor_pools,
                   samplers = gpu.samplers,
                   uniform_buffers = gpu.uniform_buffers]() {
        auto context = lifetime.lock();
        if (!context) {
            return;
        }
        const VkDevice device = context->device();
        for (const MaterialUniformBuffer& uniform : uniform_buffers) {
            BufferAllocation allocation;
            allocation.buffer = VulkanMaterialHelpers::toBuffer(uniform.buffer);
            allocation.memory = VulkanMaterialHelpers::toMemory(uniform.memory);
            allocation.size = uniform.total_size;
            allocation.mapped = uniform.mapped;
#if defined(LOOM_VMA_FOUND)
            allocation.vma_allocation =
                reinterpret_cast<VmaAllocation>(uniform.vma_allocation);
#endif
            context->destroyBuffer(allocation);
        }
        for (const MaterialSampler& sampler : samplers) {
            if (sampler.sampler != nullptr) {
                vkDestroySampler(
                    device, reinterpret_cast<VkSampler>(sampler.sampler),
                    nullptr);
            }
            if (sampler.element_samplers) {
                for (void* element : *sampler.element_samplers) {
                    if (element != nullptr) {
                        vkDestroySampler(
                            device, reinterpret_cast<VkSampler>(element),
                            nullptr);
                    }
                }
            }
        }
        for (const MaterialDescriptorPool& pool : descriptor_pools) {
            if (pool.pool != nullptr) {
                vkDestroyDescriptorPool(
                    device, reinterpret_cast<VkDescriptorPool>(pool.pool),
                    nullptr);
            }
        }
        if (pipeline_layout != nullptr) {
            vkDestroyPipelineLayout(
                device, reinterpret_cast<VkPipelineLayout>(pipeline_layout),
                nullptr);
        }
        if (descriptor_set_layout != nullptr) {
            vkDestroyDescriptorSetLayout(
                device,
                reinterpret_cast<VkDescriptorSetLayout>(descriptor_set_layout),
                nullptr);
        }
        if (vertex_shader != nullptr) {
            vkDestroyShaderModule(
                device, reinterpret_cast<VkShaderModule>(vertex_shader),
                nullptr);
        }
        if (fragment_shader != nullptr) {
            vkDestroyShaderModule(
                device, reinterpret_cast<VkShaderModule>(fragment_shader),
                nullptr);
        }
        if (geometry_shader != nullptr) {
            vkDestroyShaderModule(
                device, reinterpret_cast<VkShaderModule>(geometry_shader),
                nullptr);
        }
        if (tessellation_control_shader != nullptr) {
            vkDestroyShaderModule(
                device,
                reinterpret_cast<VkShaderModule>(tessellation_control_shader),
                nullptr);
        }
        if (tessellation_evaluation_shader != nullptr) {
            vkDestroyShaderModule(
                device,
                reinterpret_cast<VkShaderModule>(
                    tessellation_evaluation_shader),
                nullptr);
        }
        if (compute_shader != nullptr) {
            vkDestroyShaderModule(
                device, reinterpret_cast<VkShaderModule>(compute_shader),
                nullptr);
        }
    };

    gpu.runtime_descriptor_array_supported =
        context.supportsRuntimeDescriptorArray();

    extra_modules.release();
    return gpu;
}

}  // namespace loom::detail
