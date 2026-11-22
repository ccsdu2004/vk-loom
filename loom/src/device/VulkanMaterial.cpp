#include "VulkanMaterial.h"

#include "VulkanConversions.h"

#include "VulkanContext.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <utility>
#include <vector>

namespace loom::detail {
namespace {

constexpr VkShaderStageFlags kGraphicsShaderStages =
    VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT |
    VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT |
    VK_SHADER_STAGE_GEOMETRY_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

class VulkanMaterialHelpers final {
public:
    static Expected<std::vector<std::byte>, Error> readSpirv(const std::string& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        return Error{Error::Code::ShaderFileNotFound,
                     "create_material: cannot open shader '" + path + "'"};
    }

    const std::streamsize size = file.tellg();
    if (size <= 0 || (size % 4) != 0) {
        return Error{Error::Code::ShaderCompileFailed,
                     "create_material: shader '" + path +
                         "' is not valid SPIR-V"};
    }

    std::vector<std::byte> bytes(static_cast<size_t>(size));
    file.seekg(0, std::ios::beg);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), size)) {
        return Error{Error::Code::ShaderFileNotFound,
                     "create_material: cannot read shader '" + path + "'"};
    }
    return bytes;
}

    static Expected<VkShaderModule, Error> createShaderModule(
    VkDevice device, const std::vector<std::byte>& bytes,
    const std::string& path) {
    VkShaderModuleCreateInfo create_info{};
    create_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    create_info.codeSize = bytes.size();
    create_info.pCode = reinterpret_cast<const uint32_t*>(bytes.data());

    VkShaderModule module = VK_NULL_HANDLE;
    const VkResult result =
        vkCreateShaderModule(device, &create_info, nullptr, &module);
    if (result != VK_SUCCESS) {
        return Error{Error::Code::ShaderCompileFailed,
                     "create_material: vkCreateShaderModule failed for '" +
                         path + "'"};
    }
    return module;
}

    static VkBuffer toBuffer(void* handle) noexcept {
    return reinterpret_cast<VkBuffer>(handle);
}

    static VkDeviceMemory toMemory(void* handle) noexcept {
    return reinterpret_cast<VkDeviceMemory>(handle);
}

    static VkSampler createSampler(VkDevice device, const SamplerDesc& desc,
                        bool anisotropy_supported,
                        float max_anisotropy) noexcept {
    VkSamplerCreateInfo sampler_info{};
    sampler_info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sampler_info.magFilter = toVulkanFilter(desc.mag_filter);
    sampler_info.minFilter = toVulkanFilter(desc.min_filter);
    sampler_info.mipmapMode = toVulkanMipmapMode(desc.mipmap_mode);
    sampler_info.addressModeU = toVulkanAddressMode(desc.address_u);
    sampler_info.addressModeV = toVulkanAddressMode(desc.address_v);
    sampler_info.addressModeW = toVulkanAddressMode(desc.address_w);
    sampler_info.mipLodBias = desc.mip_lod_bias;
    sampler_info.minLod = desc.min_lod;
    sampler_info.maxLod = desc.max_lod;
    if (desc.anisotropy_enable && anisotropy_supported) {
        sampler_info.anisotropyEnable = VK_TRUE;
        const float requested = static_cast<float>(
            desc.max_anisotropy == 0 ? 1 : desc.max_anisotropy);
        sampler_info.maxAnisotropy =
            std::max(1.0f, std::min(requested, max_anisotropy));
    }

    VkSampler sampler = VK_NULL_HANDLE;
    if (vkCreateSampler(device, &sampler_info, nullptr, &sampler) !=
        VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }
    return sampler;
}

};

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

    std::vector<VkDescriptorSetLayoutBinding> bindings;
    std::vector<VkDescriptorPoolSize> pool_sizes;
    std::vector<MaterialDescriptorPoolSize> descriptor_pool_sizes;
    bindings.reserve(desc.uniform_buffers.size() + desc.storage_buffers.size() +
                     desc.image_views.size());

    for (const UniformBufferDesc& uniform : desc.uniform_buffers) {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = uniform.binding;
        binding.descriptorType =
            use_push_descriptors ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
                                 : VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
        binding.descriptorCount = 1;
        binding.stageFlags =
            descriptor_stages;
        bindings.push_back(binding);
    }
    for (const StorageBufferDesc& storage : desc.storage_buffers) {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = storage.binding;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        binding.descriptorCount = 1;
        binding.stageFlags =
            descriptor_stages;
        bindings.push_back(binding);
    }
    for (const UniformTexelBufferDesc& texel : desc.uniform_texel_buffers) {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = texel.binding;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
        binding.descriptorCount = 1;
        binding.stageFlags = descriptor_stages;
        bindings.push_back(binding);
    }
    for (const StorageTexelBufferDesc& texel : desc.storage_texel_buffers) {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = texel.binding;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER;
        binding.descriptorCount = 1;
        binding.stageFlags = descriptor_stages;
        bindings.push_back(binding);
    }
    bool has_runtime_array = false;
    bool has_update_after_bind = false;
    const bool update_after_bind_supported =
        context.supportsDescriptorUpdateAfterBind();
    std::vector<VkDescriptorBindingFlags> binding_flags;
    binding_flags.reserve(bindings.size() + desc.image_views.size());
    binding_flags.resize(bindings.size(), 0);
    for (const ImageViewDesc& image : desc.image_views) {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = image.binding;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        const bool runtime =
            image.runtime_array && context.supportsRuntimeDescriptorArray();
        if (runtime) {
            has_runtime_array = true;
            binding.descriptorCount = std::max(1u, image.max_descriptors);
        } else {
            binding.descriptorCount =
                image.descriptor_count == 0 ? 1 : image.descriptor_count;
        }
        binding.stageFlags =
            descriptor_stages;
        bindings.push_back(binding);
        VkDescriptorBindingFlags flags =
            runtime ? VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT : 0;
        if (runtime && update_after_bind_supported) {
            flags |= VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT;
            has_update_after_bind = true;
        }
        binding_flags.push_back(flags);
    }
    for (const StorageImageDesc& image : desc.storage_images) {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = image.binding;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        const bool runtime =
            image.runtime_array && context.supportsRuntimeDescriptorArray();
        if (runtime) {
            has_runtime_array = true;
            binding.descriptorCount = std::max(1u, image.max_descriptors);
        } else {
            binding.descriptorCount = 1;
        }
        binding.stageFlags = descriptor_stages;
        bindings.push_back(binding);
        VkDescriptorBindingFlags flags =
            runtime ? VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT : 0;
        if (runtime && update_after_bind_supported) {
            flags |= VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT;
            has_update_after_bind = true;
        }
        binding_flags.push_back(flags);
    }
    for (const InputAttachmentDesc& input : desc.input_attachments) {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = input.binding;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT;
        binding.descriptorCount = 1;
        binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        bindings.push_back(binding);
        binding_flags.push_back(0);
    }

    VkDescriptorSetLayoutCreateInfo layout_info{};
    layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    if (use_push_descriptors) {
        layout_info.flags =
            VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
    }
    if (has_update_after_bind) {
        layout_info.flags |=
            VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
    }
    VkDescriptorSetLayoutBindingFlagsCreateInfo binding_flags_info{};
    if (has_runtime_array) {
        binding_flags_info.sType =
            VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO;
        binding_flags_info.bindingCount =
            static_cast<uint32_t>(binding_flags.size());
        binding_flags_info.pBindingFlags = binding_flags.data();
        layout_info.pNext = &binding_flags_info;
    }
    layout_info.bindingCount = static_cast<uint32_t>(bindings.size());
    layout_info.pBindings = bindings.empty() ? nullptr : bindings.data();

    VkDescriptorSetLayout descriptor_set_layout = VK_NULL_HANDLE;
    VkResult result = vkCreateDescriptorSetLayout(
        device, &layout_info, nullptr, &descriptor_set_layout);
    if (result != VK_SUCCESS) {
        cleanup_base();
        return Error{Error::Code::VulkanCreationFailed,
                     "create_material: vkCreateDescriptorSetLayout failed"};
    }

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
    result = vkCreatePipelineLayout(device, &pipeline_layout_info, nullptr,
                                    &pipeline_layout);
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

    VkDescriptorPool descriptor_pool = VK_NULL_HANDLE;
    VkDescriptorSet descriptor_set = VK_NULL_HANDLE;
    if (!bindings.empty() && !use_push_descriptors) {
        uint32_t uniform_count = 0;
        uint32_t storage_count = 0;
        uint32_t image_count = 0;
        uint32_t uniform_texel_count = 0;
        uint32_t storage_texel_count = 0;
        uint32_t input_attachment_count = 0;
        uint32_t storage_image_count = 0;
        for (const VkDescriptorSetLayoutBinding& binding : bindings) {
            if (binding.descriptorType ==
                VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC) {
                uniform_count += binding.descriptorCount;
            } else if (binding.descriptorType ==
                       VK_DESCRIPTOR_TYPE_STORAGE_BUFFER) {
                storage_count += binding.descriptorCount;
            } else if (binding.descriptorType ==
                       VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER) {
                uniform_texel_count += binding.descriptorCount;
            } else if (binding.descriptorType ==
                       VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER) {
                storage_texel_count += binding.descriptorCount;
            } else if (binding.descriptorType ==
                       VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT) {
                input_attachment_count += binding.descriptorCount;
            } else if (binding.descriptorType ==
                       VK_DESCRIPTOR_TYPE_STORAGE_IMAGE) {
                storage_image_count += binding.descriptorCount;
            } else {
                image_count += binding.descriptorCount;
            }
        }

        if (uniform_count > 0) {
            pool_sizes.push_back(
                VkDescriptorPoolSize{
                    VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC,
                    uniform_count});
        }
        if (storage_count > 0) {
            pool_sizes.push_back(
                VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                     storage_count});
        }
        if (uniform_texel_count > 0) {
            pool_sizes.push_back(
                VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER,
                                     uniform_texel_count});
        }
        if (storage_texel_count > 0) {
            pool_sizes.push_back(
                VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER,
                                     storage_texel_count});
        }
        if (input_attachment_count > 0) {
            pool_sizes.push_back(
                VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT,
                                     input_attachment_count});
        }
        if (storage_image_count > 0) {
            pool_sizes.push_back(
                VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
                                     storage_image_count});
        }
        if (image_count > 0) {
            pool_sizes.push_back(
                VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                                     image_count});
        }

        // Record per-set counts for growing pools later, and reserve enough
        // descriptors in the first pool for several descriptor-set variants.
        descriptor_pool_sizes.reserve(pool_sizes.size());
        for (VkDescriptorPoolSize& size : pool_sizes) {
            descriptor_pool_sizes.push_back(
                MaterialDescriptorPoolSize{static_cast<uint32_t>(size.type),
                                           size.descriptorCount});
            size.descriptorCount *= kMaterialDescriptorSetPageSize;
        }

        VkDescriptorPoolCreateInfo pool_info{};
        pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        if (has_update_after_bind) {
            pool_info.flags =
                VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
        }
        pool_info.maxSets = kMaterialDescriptorSetPageSize;
        pool_info.poolSizeCount = static_cast<uint32_t>(pool_sizes.size());
        pool_info.pPoolSizes = pool_sizes.data();

        result = vkCreateDescriptorPool(device, &pool_info, nullptr,
                                        &descriptor_pool);
        if (result != VK_SUCCESS) {
            for (BufferAllocation& created : uniform_allocations) {
                context.destroyBuffer(created);
            }
            vkDestroyPipelineLayout(device, pipeline_layout, nullptr);
            vkDestroyDescriptorSetLayout(device, descriptor_set_layout,
                                         nullptr);
            cleanup_base();
            return Error{Error::Code::VulkanCreationFailed,
                         "create_material: vkCreateDescriptorPool failed"};
        }

        VkDescriptorSetAllocateInfo allocate_info{};
        allocate_info.sType =
            VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocate_info.descriptorPool = descriptor_pool;
        allocate_info.descriptorSetCount = 1;
        allocate_info.pSetLayouts = &descriptor_set_layout;

        result = vkAllocateDescriptorSets(device, &allocate_info,
                                          &descriptor_set);
        if (result != VK_SUCCESS) {
            vkDestroyDescriptorPool(device, descriptor_pool, nullptr);
            for (BufferAllocation& created : uniform_allocations) {
                context.destroyBuffer(created);
            }
            vkDestroyPipelineLayout(device, pipeline_layout, nullptr);
            vkDestroyDescriptorSetLayout(device, descriptor_set_layout,
                                         nullptr);
            cleanup_base();
            return Error{Error::Code::VulkanCreationFailed,
                         "create_material: vkAllocateDescriptorSets failed"};
        }

        if (!uniform_allocations.empty()) {
            std::vector<VkDescriptorBufferInfo> buffer_infos;
            std::vector<VkWriteDescriptorSet> writes;
            buffer_infos.reserve(uniform_allocations.size());
            writes.reserve(uniform_allocations.size());
            for (size_t index = 0; index < uniform_allocations.size();
                 ++index) {
                VkDescriptorBufferInfo info{};
                info.buffer = uniform_allocations[index].buffer;
                info.offset = 0;
                info.range = desc.uniform_buffers[index].size;
                buffer_infos.push_back(info);

                VkWriteDescriptorSet write{};
                write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                write.dstSet = descriptor_set;
                write.dstBinding = desc.uniform_buffers[index].binding;
                write.descriptorCount = 1;
                write.descriptorType =
                    VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
                write.pBufferInfo = nullptr;
                writes.push_back(write);
            }
            for (size_t index = 0; index < writes.size(); ++index) {
                writes[index].pBufferInfo = &buffer_infos[index];
            }
            vkUpdateDescriptorSets(device, static_cast<uint32_t>(writes.size()),
                                   writes.data(), 0, nullptr);
        }
    }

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
    gpu.descriptor_pool_sizes = std::move(descriptor_pool_sizes);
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
