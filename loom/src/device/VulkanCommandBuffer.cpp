#include "VulkanCommandBuffer.h"

#include "VulkanMaterial.h"
#include "VulkanPipelineCache.h"

#include <loom/BufferView.h>
#include <loom/Material.h>
#include <loom/QueryPool.h>
#include <loom/RecordedCommands.h>
#include <loom/internal/Buffer.h>
#include <loom/internal/ResourceFactory.h>
#include <loom/internal/Texture.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <variant>
#include <vector>

namespace loom::detail {
namespace {

std::mutex g_material_bind_mutex;

uint32_t allocateUniformSlice(const MaterialGpuData& gpu) {
    if (gpu.uniform_buffers.empty() || !gpu.uniform_slice_cursor) {
        return 0;
    }
    return gpu.uniform_slice_cursor->fetch_add(
               1, std::memory_order_relaxed) %
           kUniformBufferSlices;
}

bool descriptorChanged(std::vector<DescriptorCacheEntry>& cache,
                       uint32_t binding, const void* value) {
    for (DescriptorCacheEntry& entry : cache) {
        if (entry.binding == binding) {
            if (entry.value == value) {
                return false;
            }
            entry.value = value;
            return true;
        }
    }
    cache.push_back(DescriptorCacheEntry{binding, value});
    return true;
}

}  // namespace

VulkanCommandBuffer::VulkanCommandBuffer(
    VkCommandBuffer command_buffer, VkDevice device,
    VulkanPipelineCache* pipeline_cache,
    PFN_vkCmdPushDescriptorSetKHR push_descriptor_set) noexcept
    : command_buffer_(command_buffer),
      device_(device),
      pipeline_cache_(pipeline_cache),
      push_descriptor_set_(push_descriptor_set) {}

void VulkanCommandBuffer::uploadUniforms(
    const MaterialGpuData& gpu,
    std::span<const Material::BindingSnapshot> bindings, uint32_t slice) {
    if (gpu.uniform_buffers.empty() || slice >= kUniformBufferSlices) {
        return;
    }

    for (const MaterialUniformBuffer& uniform : gpu.uniform_buffers) {
        if (uniform.mapped == nullptr) {
            continue;
        }
        auto* destination = static_cast<std::byte*>(uniform.mapped) +
                            static_cast<size_t>(slice) * uniform.stride;
        std::memset(destination, 0, static_cast<size_t>(uniform.size));
    }

    for (const Material::BindingSnapshot& binding : bindings) {
        if (binding.uniform_data.empty()) {
            continue;
        }
        for (const MaterialUniformBuffer& uniform : gpu.uniform_buffers) {
            if (uniform.binding != binding.binding ||
                uniform.mapped == nullptr) {
                continue;
            }
            const size_t copy_size = std::min<size_t>(
                binding.uniform_data.size(), static_cast<size_t>(uniform.size));
            auto* destination = static_cast<std::byte*>(uniform.mapped) +
                                static_cast<size_t>(slice) * uniform.stride;
            std::memcpy(destination, binding.uniform_data.data(), copy_size);
            break;
        }
    }
}

std::vector<uint32_t> VulkanCommandBuffer::dynamicUniformOffsets(
    const MaterialGpuData& gpu, uint32_t slice) const {
    std::vector<const MaterialUniformBuffer*> sorted;
    sorted.reserve(gpu.uniform_buffers.size());
    for (const MaterialUniformBuffer& uniform : gpu.uniform_buffers) {
        sorted.push_back(&uniform);
    }
    std::sort(sorted.begin(), sorted.end(),
              [](const MaterialUniformBuffer* lhs,
                 const MaterialUniformBuffer* rhs) {
                  return lhs->binding < rhs->binding;
              });

    std::vector<uint32_t> offsets;
    offsets.reserve(sorted.size());
    for (const MaterialUniformBuffer* uniform : sorted) {
        offsets.push_back(
            static_cast<uint32_t>(static_cast<uint64_t>(slice) * uniform->stride));
    }
    return offsets;
}

void VulkanCommandBuffer::bindVertexBuffer(uint32_t binding,
                                           BufferHandle buffer,
                                           uint64_t offset) {
    if (command_buffer_ == VK_NULL_HANDLE || !buffer) {
        return;
    }
    auto vk_buffer =
        reinterpret_cast<VkBuffer>(buffer.get()->nativeHandle());
    if (vk_buffer == VK_NULL_HANDLE) {
        return;
    }
    const VkDeviceSize vk_offset = offset;
    vkCmdBindVertexBuffers(command_buffer_, binding, 1, &vk_buffer,
                           &vk_offset);
}

void VulkanCommandBuffer::bindInstanceBuffer(uint32_t binding,
                                             BufferHandle buffer,
                                             uint64_t offset) {
    bindVertexBuffer(binding, buffer, offset);
}

void VulkanCommandBuffer::bindIndexBuffer(BufferHandle buffer,
                                          uint64_t offset) {
    if (command_buffer_ == VK_NULL_HANDLE || !buffer) {
        return;
    }
    auto vk_buffer =
        reinterpret_cast<VkBuffer>(buffer.get()->nativeHandle());
    if (vk_buffer == VK_NULL_HANDLE) {
        return;
    }
    vkCmdBindIndexBuffer(command_buffer_, vk_buffer, offset,
                         VK_INDEX_TYPE_UINT32);
}

bool VulkanCommandBuffer::pushDescriptors(
    const MaterialGpuData& gpu,
    std::span<const Material::BindingSnapshot> bindings, uint32_t slice,
    VkPipelineBindPoint bind_point) {
    if (push_descriptor_set_ == nullptr || command_buffer_ == VK_NULL_HANDLE ||
        gpu.pipeline_layout == nullptr) {
        return false;
    }
    const auto pipeline_layout =
        reinterpret_cast<VkPipelineLayout>(gpu.pipeline_layout);

    std::vector<VkDescriptorBufferInfo> buffer_infos;
    std::vector<VkDescriptorImageInfo> image_infos;
    std::vector<VkBufferView> texel_views;
    struct PendingWrite {
        VkDescriptorType type;
        uint32_t         binding;
        uint32_t         count;
        uint32_t         first;
    };
    std::vector<PendingWrite> pending;
    buffer_infos.reserve(bindings.size() + gpu.uniform_buffers.size());
    image_infos.reserve(bindings.size());
    texel_views.reserve(bindings.size());
    pending.reserve(bindings.size() + gpu.uniform_buffers.size());

    for (const MaterialUniformBuffer& uniform : gpu.uniform_buffers) {
        if (uniform.buffer == nullptr) {
            continue;
        }
        VkDescriptorBufferInfo info{};
        info.buffer = reinterpret_cast<VkBuffer>(uniform.buffer);
        info.offset = static_cast<uint64_t>(slice) * uniform.stride;
        info.range = uniform.size;
        pending.push_back(
            {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, uniform.binding, 1,
             static_cast<uint32_t>(buffer_infos.size())});
        buffer_infos.push_back(info);
    }

    for (const Material::BindingSnapshot& binding : bindings) {
        std::span<const TextureHandle> textures = binding.textures;
        TextureHandle single;
        if (textures.empty() &&
            std::holds_alternative<TextureHandle>(binding.resource)) {
            single = std::get<TextureHandle>(binding.resource);
            if (single) {
                textures = std::span<const TextureHandle>(&single, 1);
            }
        }
        if (!textures.empty()) {
            VkSampler sampler = VK_NULL_HANDLE;
            const MaterialSampler* sampler_entry = nullptr;
            if (!binding.input_attachment && !binding.storage_image) {
                for (const MaterialSampler& entry : gpu.samplers) {
                    if (entry.binding == binding.binding) {
                        sampler_entry = &entry;
                        sampler =
                            reinterpret_cast<VkSampler>(entry.sampler);
                        break;
                    }
                }
            }
            if (binding.input_attachment || binding.storage_image ||
                sampler != VK_NULL_HANDLE) {
                const uint32_t first =
                    static_cast<uint32_t>(image_infos.size());
                uint32_t count = 0;
                for (size_t texture_index = 0;
                     texture_index < textures.size(); ++texture_index) {
                    const TextureHandle& texture = textures[texture_index];
                    if (!texture || texture.get()->nativeView() == nullptr) {
                        break;
                    }
                    VkDescriptorImageInfo info{};
                    info.sampler = sampler;
                    if (sampler_entry != nullptr &&
                        sampler_entry->element_samplers &&
                        texture_index <
                            sampler_entry->element_samplers->size()) {
                        info.sampler = reinterpret_cast<VkSampler>(
                            (*sampler_entry->element_samplers)[texture_index]);
                    }
                    info.imageView = reinterpret_cast<VkImageView>(
                        texture.get()->nativeView());
                    info.imageLayout = binding.storage_image
                                           ? VK_IMAGE_LAYOUT_GENERAL
                                           : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                    image_infos.push_back(info);
                    ++count;
                }
                if (count == textures.size()) {
                    VkDescriptorType type =
                        VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                    if (binding.input_attachment) {
                        type = VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT;
                    } else if (binding.storage_image) {
                        type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
                    }
                    pending.push_back(
                        {type, binding.binding, count, first});
                }
            }
        }

        if (std::holds_alternative<BufferHandle>(binding.resource)) {
            const BufferHandle buffer =
                std::get<BufferHandle>(binding.resource);
            if (buffer && buffer.get()->nativeHandle() != nullptr) {
                VkDescriptorBufferInfo info{};
                info.buffer = reinterpret_cast<VkBuffer>(
                    buffer.get()->nativeHandle());
                info.offset = 0;
                info.range = VK_WHOLE_SIZE;
                pending.push_back(
                    {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, binding.binding, 1,
                     static_cast<uint32_t>(buffer_infos.size())});
                buffer_infos.push_back(info);
            }
        }

        if (binding.buffer_view &&
            binding.buffer_view.get()->nativeHandle() != nullptr) {
            auto* view = binding.buffer_view.get();
            const VkDescriptorType type =
                view->type() == TexelBufferType::Storage
                    ? VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER
                    : VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
            pending.push_back({type, binding.binding, 1,
                               static_cast<uint32_t>(texel_views.size())});
            texel_views.push_back(
                reinterpret_cast<VkBufferView>(view->nativeHandle()));
        }
    }

    if (pending.empty()) {
        return true;
    }

    std::vector<VkWriteDescriptorSet> writes;
    writes.reserve(pending.size());
    for (const PendingWrite& entry : pending) {
        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstBinding = entry.binding;
        write.descriptorCount = entry.count;
        write.descriptorType = entry.type;
        switch (entry.type) {
            case VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER:
            case VK_DESCRIPTOR_TYPE_STORAGE_BUFFER:
                write.pBufferInfo = &buffer_infos[entry.first];
                break;
            case VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
            case VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT:
                write.pImageInfo = &image_infos[entry.first];
                break;
            case VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER:
            case VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER:
                write.pTexelBufferView = &texel_views[entry.first];
                break;
            default:
                break;
        }
        writes.push_back(write);
    }

    push_descriptor_set_(command_buffer_, bind_point, pipeline_layout, 0,
                         static_cast<uint32_t>(writes.size()), writes.data());
    return true;
}

void VulkanCommandBuffer::bindMaterial(MaterialHandle material) {
    (void)material;
    static bool warned = false;
    if (!warned) {
        std::fprintf(stderr,
                     "loom: bindMaterial(material) requires a vertex layout; "
                     "use bindMaterial(material, layout)\n");
        warned = true;
    }
    pipeline_bound_ = false;
}

void VulkanCommandBuffer::bindMaterial(MaterialHandle material,
                                       const VertexLayout& layout) {
    pipeline_bound_ = false;
    if (command_buffer_ == VK_NULL_HANDLE || !material ||
        pipeline_cache_ == nullptr) {
        return;
    }

    const Material& material_ref = *material.get();
    const auto bindings = material_ref.bindingSnapshot();
    const auto push_constants = material_ref.pushConstantsSnapshot();
    std::lock_guard<std::mutex> bind_lock(g_material_bind_mutex);
    const MaterialGpuData& gpu =
        ResourceFactory::materialGpuData(material_ref);
    auto& mutable_gpu = const_cast<MaterialGpuData&>(gpu);
    const VkPipeline pipeline = pipeline_cache_->getOrCreate(
        gpu, layout, depth_attachment_, depth_format_,
        color_attachment_formats_, active_render_pass_, active_subpass_);
    if (pipeline == VK_NULL_HANDLE) {
        return;
    }

    vkCmdBindPipeline(command_buffer_, VK_PIPELINE_BIND_POINT_GRAPHICS,
                      pipeline);
    vkCmdSetLineWidth(command_buffer_,
                      gpu.line_width <= 0.0f ? 1.0f : gpu.line_width);

    const uint32_t uniform_slice = allocateUniformSlice(gpu);
    uploadUniforms(gpu, bindings, uniform_slice);
    const std::vector<uint32_t> dynamic_offsets =
        dynamicUniformOffsets(gpu, uniform_slice);

    if (gpu.push_descriptors) {
        (void)pushDescriptors(gpu, bindings, uniform_slice,
                              VK_PIPELINE_BIND_POINT_GRAPHICS);
        const auto pipeline_layout =
            reinterpret_cast<VkPipelineLayout>(gpu.pipeline_layout);
        if (pipeline_layout != VK_NULL_HANDLE && !push_constants.empty()) {
            vkCmdPushConstants(
                command_buffer_, pipeline_layout,
                VK_SHADER_STAGE_VERTEX_BIT |
                    VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT |
                    VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT |
                    VK_SHADER_STAGE_GEOMETRY_BIT |
                    VK_SHADER_STAGE_FRAGMENT_BIT,
                0, static_cast<uint32_t>(push_constants.size()),
                push_constants.data());
        }
        pipeline_bound_ = true;
        return;
    }

    const auto descriptor_set =
        reinterpret_cast<VkDescriptorSet>(gpu.descriptor_set);
    if (descriptor_set != VK_NULL_HANDLE) {
        struct ImageWrite {
            uint32_t                     binding = 0;
            uint32_t                     count = 0;
            VkDescriptorType             type =
                VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            std::vector<VkDescriptorImageInfo> infos;
        };
        std::vector<ImageWrite> image_writes;
        image_writes.reserve(bindings.size());

        for (const Material::BindingSnapshot& binding : bindings) {
            if (!binding.uniform_data.empty()) {
                continue;
            }

            std::span<const TextureHandle> textures = binding.textures;
            TextureHandle single;
            if (textures.empty()) {
                if (!std::holds_alternative<TextureHandle>(binding.resource)) {
                    continue;
                }
                single = std::get<TextureHandle>(binding.resource);
                if (!single) {
                    continue;
                }
                textures = std::span<const TextureHandle>(&single, 1);
            }

            VkSampler sampler = VK_NULL_HANDLE;
            const MaterialSampler* sampler_entry = nullptr;
            if (!binding.input_attachment && !binding.storage_image) {
                for (const MaterialSampler& entry : gpu.samplers) {
                    if (entry.binding == binding.binding) {
                        sampler_entry = &entry;
                        sampler =
                            reinterpret_cast<VkSampler>(entry.sampler);
                        break;
                    }
                }
                if (sampler == VK_NULL_HANDLE) {
                    continue;
                }
            }

            const bool array =
                textures.size() > 1 || binding.storage_image;
            std::vector<DescriptorCacheEntry>& cache =
                binding.input_attachment
                    ? mutable_gpu.bound_input_attachments
                    : (binding.storage_image
                           ? mutable_gpu.bound_storage_images
                           : mutable_gpu.bound_images);
            if (!array &&
                !descriptorChanged(cache, binding.binding,
                                   textures.front().get()->nativeView())) {
                continue;
            }

            ImageWrite write;
            write.binding = binding.binding;
            write.count = static_cast<uint32_t>(textures.size());
            write.type = binding.input_attachment
                             ? VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT
                             : (binding.storage_image
                                    ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE
                                    : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
            write.infos.reserve(textures.size());
            bool valid = true;
            for (size_t texture_index = 0;
                 texture_index < textures.size(); ++texture_index) {
                const TextureHandle& texture = textures[texture_index];
                if (!texture || texture.get()->nativeView() == nullptr) {
                    valid = false;
                    break;
                }
                VkDescriptorImageInfo info{};
                info.sampler = sampler;
                if (sampler_entry != nullptr &&
                    sampler_entry->element_samplers &&
                    texture_index <
                        sampler_entry->element_samplers->size()) {
                    info.sampler = reinterpret_cast<VkSampler>(
                        (*sampler_entry->element_samplers)[texture_index]);
                }
                info.imageView = reinterpret_cast<VkImageView>(
                    texture.get()->nativeView());
                info.imageLayout = binding.storage_image
                                       ? VK_IMAGE_LAYOUT_GENERAL
                                       : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                write.infos.push_back(info);
            }
            if (valid && !write.infos.empty()) {
                image_writes.push_back(std::move(write));
            }
        }

        if (!image_writes.empty()) {
            std::vector<VkWriteDescriptorSet> writes(image_writes.size());
            for (size_t index = 0; index < image_writes.size(); ++index) {
                writes[index].sType =
                    VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                writes[index].dstSet = descriptor_set;
                writes[index].dstBinding = image_writes[index].binding;
                writes[index].descriptorCount = image_writes[index].count;
                writes[index].descriptorType = image_writes[index].type;
                writes[index].pImageInfo =
                    image_writes[index].infos.data();
            }
            vkUpdateDescriptorSets(
                device_, static_cast<uint32_t>(writes.size()), writes.data(),
                0, nullptr);
        }
    }

    if (descriptor_set != VK_NULL_HANDLE) {
        std::vector<VkDescriptorBufferInfo> storage_infos;
        std::vector<VkWriteDescriptorSet> storage_writes;
        storage_infos.reserve(bindings.size());
        storage_writes.reserve(bindings.size());
        for (const Material::BindingSnapshot& binding : bindings) {
            if (!std::holds_alternative<BufferHandle>(binding.resource)) {
                continue;
            }
            const BufferHandle buffer = std::get<BufferHandle>(binding.resource);
            if (!buffer) {
                continue;
            }
            auto vk_buffer =
                reinterpret_cast<VkBuffer>(buffer.get()->nativeHandle());
            if (vk_buffer == VK_NULL_HANDLE) {
                continue;
            }
            if (!descriptorChanged(mutable_gpu.bound_storage,
                                   binding.binding, vk_buffer)) {
                continue;
            }

            VkDescriptorBufferInfo info{};
            info.buffer = vk_buffer;
            info.offset = 0;
            info.range = VK_WHOLE_SIZE;
            storage_infos.push_back(info);

            VkWriteDescriptorSet write{};
            write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet = descriptor_set;
            write.dstBinding = binding.binding;
            write.descriptorCount = 1;
            write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            write.pBufferInfo = nullptr;
            storage_writes.push_back(write);
        }
        for (size_t index = 0; index < storage_writes.size(); ++index) {
            storage_writes[index].pBufferInfo = &storage_infos[index];
        }
        if (!storage_writes.empty()) {
            vkUpdateDescriptorSets(device_,
                                   static_cast<uint32_t>(storage_writes.size()),
                                   storage_writes.data(), 0, nullptr);
        }

        std::vector<VkBufferView> texel_views;
        std::vector<VkWriteDescriptorSet> texel_writes;
        texel_views.reserve(bindings.size());
        texel_writes.reserve(bindings.size());
        for (const Material::BindingSnapshot& binding : bindings) {
            if (!binding.buffer_view) {
                continue;
            }
            auto* view = binding.buffer_view.get();
            if (view->nativeHandle() == nullptr) {
                continue;
            }
            if (!descriptorChanged(mutable_gpu.bound_texel_buffers,
                                   binding.binding,
                                   view->nativeHandle())) {
                continue;
            }
            texel_views.push_back(
                reinterpret_cast<VkBufferView>(view->nativeHandle()));
            VkWriteDescriptorSet write{};
            write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet = descriptor_set;
            write.dstBinding = binding.binding;
            write.descriptorCount = 1;
            write.descriptorType =
                view->type() == TexelBufferType::Storage
                    ? VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER
                    : VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
            texel_writes.push_back(write);
        }
        for (size_t index = 0; index < texel_writes.size(); ++index) {
            texel_writes[index].pTexelBufferView = &texel_views[index];
        }
        if (!texel_writes.empty()) {
            vkUpdateDescriptorSets(
                device_, static_cast<uint32_t>(texel_writes.size()),
                texel_writes.data(), 0, nullptr);
        }

        const auto pipeline_layout =
            reinterpret_cast<VkPipelineLayout>(gpu.pipeline_layout);
        vkCmdBindDescriptorSets(
            command_buffer_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_layout,
            0, 1, &descriptor_set,
            static_cast<uint32_t>(dynamic_offsets.size()),
            dynamic_offsets.empty() ? nullptr : dynamic_offsets.data());

        if (pipeline_layout != VK_NULL_HANDLE && !push_constants.empty()) {
            vkCmdPushConstants(
                command_buffer_, pipeline_layout,
                VK_SHADER_STAGE_VERTEX_BIT |
                    VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT |
                    VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT |
                    VK_SHADER_STAGE_GEOMETRY_BIT |
                    VK_SHADER_STAGE_FRAGMENT_BIT,
                0, static_cast<uint32_t>(push_constants.size()),
                push_constants.data());
        }
    }

    pipeline_bound_ = true;
}

void VulkanCommandBuffer::bindComputeMaterial(MaterialHandle material) {
    compute_pipeline_bound_ = false;
    if (command_buffer_ == VK_NULL_HANDLE || !material ||
        pipeline_cache_ == nullptr) {
        return;
    }

    const Material& material_ref = *material.get();
    const auto bindings = material_ref.bindingSnapshot();
    const auto push_constants = material_ref.pushConstantsSnapshot();
    std::lock_guard<std::mutex> bind_lock(g_material_bind_mutex);
    const MaterialGpuData& gpu =
        ResourceFactory::materialGpuData(material_ref);
    auto& mutable_gpu = const_cast<MaterialGpuData&>(gpu);
    if (gpu.compute_shader == nullptr || gpu.pipeline_layout == nullptr) {
        return;
    }

    const VkPipeline pipeline = pipeline_cache_->getOrCreateCompute(
        gpu.compute_shader, gpu.pipeline_layout);
    if (pipeline == VK_NULL_HANDLE) {
        return;
    }
    vkCmdBindPipeline(command_buffer_, VK_PIPELINE_BIND_POINT_COMPUTE,
                      pipeline);

    const uint32_t uniform_slice = allocateUniformSlice(gpu);
    uploadUniforms(gpu, bindings, uniform_slice);
    const std::vector<uint32_t> dynamic_offsets =
        dynamicUniformOffsets(gpu, uniform_slice);

    if (gpu.push_descriptors) {
        (void)pushDescriptors(gpu, bindings, uniform_slice,
                              VK_PIPELINE_BIND_POINT_COMPUTE);
        const auto pipeline_layout =
            reinterpret_cast<VkPipelineLayout>(gpu.pipeline_layout);
        if (pipeline_layout != VK_NULL_HANDLE && !push_constants.empty()) {
            vkCmdPushConstants(command_buffer_, pipeline_layout,
                               VK_SHADER_STAGE_COMPUTE_BIT, 0,
                               static_cast<uint32_t>(push_constants.size()),
                               push_constants.data());
        }
        compute_pipeline_bound_ = true;
        return;
    }

    const auto descriptor_set =
        reinterpret_cast<VkDescriptorSet>(gpu.descriptor_set);
    if (descriptor_set != VK_NULL_HANDLE) {
        std::vector<VkDescriptorBufferInfo> storage_infos;
        std::vector<VkWriteDescriptorSet> storage_writes;
        storage_infos.reserve(bindings.size());
        storage_writes.reserve(bindings.size());
        for (const Material::BindingSnapshot& binding : bindings) {
            if (!std::holds_alternative<BufferHandle>(binding.resource)) {
                continue;
            }
            const BufferHandle buffer = std::get<BufferHandle>(binding.resource);
            if (!buffer) {
                continue;
            }
            auto vk_buffer =
                reinterpret_cast<VkBuffer>(buffer.get()->nativeHandle());
            if (vk_buffer == VK_NULL_HANDLE) {
                continue;
            }
            if (!descriptorChanged(mutable_gpu.bound_storage,
                                   binding.binding, vk_buffer)) {
                continue;
            }

            VkDescriptorBufferInfo info{};
            info.buffer = vk_buffer;
            info.offset = 0;
            info.range = VK_WHOLE_SIZE;
            storage_infos.push_back(info);

            VkWriteDescriptorSet write{};
            write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet = descriptor_set;
            write.dstBinding = binding.binding;
            write.descriptorCount = 1;
            write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            write.pBufferInfo = nullptr;
            storage_writes.push_back(write);
        }
        for (size_t index = 0; index < storage_writes.size(); ++index) {
            storage_writes[index].pBufferInfo = &storage_infos[index];
        }
        if (!storage_writes.empty()) {
            vkUpdateDescriptorSets(device_,
                                   static_cast<uint32_t>(storage_writes.size()),
                                   storage_writes.data(), 0, nullptr);
        }

        std::vector<VkDescriptorImageInfo> image_infos;
        std::vector<VkWriteDescriptorSet> image_writes;
        std::vector<uint32_t> image_first;
        image_infos.reserve(bindings.size());
        image_writes.reserve(bindings.size());
        image_first.reserve(bindings.size());
        for (const Material::BindingSnapshot& binding : bindings) {
            if (binding.textures.empty()) {
                continue;
            }
            VkSampler sampler = VK_NULL_HANDLE;
            const MaterialSampler* sampler_entry = nullptr;
            if (!binding.storage_image) {
                for (const MaterialSampler& entry : gpu.samplers) {
                    if (entry.binding == binding.binding) {
                        sampler_entry = &entry;
                        sampler =
                            reinterpret_cast<VkSampler>(entry.sampler);
                        break;
                    }
                }
                if (sampler == VK_NULL_HANDLE) {
                    continue;
                }
            }
            const uint32_t first =
                static_cast<uint32_t>(image_infos.size());
            uint32_t valid_count = 0;
            for (size_t element = 0; element < binding.textures.size();
                 ++element) {
                const TextureHandle& texture = binding.textures[element];
                if (!texture || texture.get()->nativeView() == nullptr) {
                    break;
                }
                VkDescriptorImageInfo info{};
                info.sampler = sampler;
                if (sampler_entry != nullptr &&
                    sampler_entry->element_samplers &&
                    element < sampler_entry->element_samplers->size()) {
                    info.sampler = reinterpret_cast<VkSampler>(
                        (*sampler_entry->element_samplers)[element]);
                }
                info.imageView = reinterpret_cast<VkImageView>(
                    texture.get()->nativeView());
                info.imageLayout = binding.storage_image
                                       ? VK_IMAGE_LAYOUT_GENERAL
                                       : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                image_infos.push_back(info);
                ++valid_count;
            }
            if (valid_count != binding.textures.size()) {
                image_infos.resize(first);
                continue;
            }
            VkWriteDescriptorSet write{};
            write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet = descriptor_set;
            write.dstBinding = binding.binding;
            write.descriptorCount = valid_count;
            write.descriptorType =
                binding.storage_image
                    ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE
                    : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            image_writes.push_back(write);
            image_first.push_back(first);
        }
        for (size_t index = 0; index < image_writes.size(); ++index) {
            image_writes[index].pImageInfo =
                &image_infos[image_first[index]];
        }
        if (!image_writes.empty()) {
            vkUpdateDescriptorSets(
                device_, static_cast<uint32_t>(image_writes.size()),
                image_writes.data(), 0, nullptr);
        }

        std::vector<VkBufferView> texel_views;
        std::vector<VkWriteDescriptorSet> texel_writes;
        texel_views.reserve(bindings.size());
        texel_writes.reserve(bindings.size());
        for (const Material::BindingSnapshot& binding : bindings) {
            if (!binding.buffer_view) {
                continue;
            }
            auto* view = binding.buffer_view.get();
            if (view->nativeHandle() == nullptr) {
                continue;
            }
            if (!descriptorChanged(mutable_gpu.bound_texel_buffers,
                                   binding.binding,
                                   view->nativeHandle())) {
                continue;
            }
            texel_views.push_back(
                reinterpret_cast<VkBufferView>(view->nativeHandle()));
            VkWriteDescriptorSet write{};
            write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet = descriptor_set;
            write.dstBinding = binding.binding;
            write.descriptorCount = 1;
            write.descriptorType =
                view->type() == TexelBufferType::Storage
                    ? VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER
                    : VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER;
            texel_writes.push_back(write);
        }
        for (size_t index = 0; index < texel_writes.size(); ++index) {
            texel_writes[index].pTexelBufferView = &texel_views[index];
        }
        if (!texel_writes.empty()) {
            vkUpdateDescriptorSets(
                device_, static_cast<uint32_t>(texel_writes.size()),
                texel_writes.data(), 0, nullptr);
        }

        const auto pipeline_layout =
            reinterpret_cast<VkPipelineLayout>(gpu.pipeline_layout);
        vkCmdBindDescriptorSets(
            command_buffer_, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline_layout,
            0, 1, &descriptor_set,
            static_cast<uint32_t>(dynamic_offsets.size()),
            dynamic_offsets.empty() ? nullptr : dynamic_offsets.data());

        if (pipeline_layout != VK_NULL_HANDLE && !push_constants.empty()) {
            vkCmdPushConstants(
                command_buffer_, pipeline_layout, VK_SHADER_STAGE_COMPUTE_BIT,
                0, static_cast<uint32_t>(push_constants.size()),
                push_constants.data());
        }
    }

    compute_pipeline_bound_ = true;
}

void VulkanCommandBuffer::dispatch(uint32_t group_count_x,
                                   uint32_t group_count_y,
                                   uint32_t group_count_z) {
    if (command_buffer_ == VK_NULL_HANDLE || !compute_pipeline_bound_) {
        return;
    }
    vkCmdDispatch(command_buffer_, group_count_x, group_count_y,
                  group_count_z);
}

void VulkanCommandBuffer::draw(uint32_t vertex_count, uint32_t instance_count,
                               uint32_t first_vertex,
                               uint32_t first_instance) {
    if (command_buffer_ == VK_NULL_HANDLE || !pipeline_bound_ ||
        !rendering_active_) {
        return;
    }
    vkCmdDraw(command_buffer_, vertex_count, instance_count, first_vertex,
              first_instance);
}

void VulkanCommandBuffer::drawIndexed(uint32_t index_count,
                                      uint32_t instance_count,
                                      uint32_t first_index,
                                      int32_t vertex_offset,
                                      uint32_t first_instance) {
    if (command_buffer_ == VK_NULL_HANDLE || !pipeline_bound_ ||
        !rendering_active_) {
        return;
    }
    vkCmdDrawIndexed(command_buffer_, index_count, instance_count,
                     first_index, vertex_offset, first_instance);
}

void VulkanCommandBuffer::drawIndexedIndirect(BufferHandle buffer,
                                              uint64_t offset,
                                              uint32_t draw_count,
                                              uint32_t stride) {
    if (command_buffer_ == VK_NULL_HANDLE || !pipeline_bound_ ||
        !rendering_active_ || !buffer) {
        return;
    }
    auto vk_buffer =
        reinterpret_cast<VkBuffer>(buffer.get()->nativeHandle());
    if (vk_buffer == VK_NULL_HANDLE) {
        return;
    }
    vkCmdDrawIndexedIndirect(command_buffer_, vk_buffer,
                             static_cast<VkDeviceSize>(offset), draw_count,
                             stride);
}

void VulkanCommandBuffer::drawIndirect(BufferHandle buffer, uint64_t offset,
                                       uint32_t draw_count, uint32_t stride) {
    if (command_buffer_ == VK_NULL_HANDLE || !pipeline_bound_ ||
        !rendering_active_ || !buffer) {
        return;
    }
    auto vk_buffer =
        reinterpret_cast<VkBuffer>(buffer.get()->nativeHandle());
    if (vk_buffer == VK_NULL_HANDLE) {
        return;
    }
    vkCmdDrawIndirect(command_buffer_, vk_buffer,
                      static_cast<VkDeviceSize>(offset), draw_count, stride);
}

void VulkanCommandBuffer::resetQueryPool(QueryPoolHandle pool,
                                          uint32_t first, uint32_t count) {
    if (command_buffer_ == VK_NULL_HANDLE || !pool ||
        pool.get()->nativeHandle() == nullptr) {
        return;
    }
    const uint32_t pool_count = pool.get()->count();
    if (pool_count == 0 || first >= pool_count) {
        return;
    }
    const uint32_t reset_count =
        count == 0 ? pool_count - first
                   : std::min(count, pool_count - first);
    vkCmdResetQueryPool(
        command_buffer_,
        reinterpret_cast<VkQueryPool>(pool.get()->nativeHandle()), first,
        reset_count);
}

void VulkanCommandBuffer::beginQuery(QueryPoolHandle pool, uint32_t index) {
    if (command_buffer_ == VK_NULL_HANDLE || !pool ||
        pool.get()->nativeHandle() == nullptr) {
        return;
    }
    if (index >= pool.get()->count()) {
        return;
    }
    const VkQueryPool query_pool =
        reinterpret_cast<VkQueryPool>(pool.get()->nativeHandle());
    active_query_pool_ = query_pool;
    active_query_index_ = index;
    vkCmdBeginQuery(command_buffer_, query_pool, index, 0);
}

void VulkanCommandBuffer::endQuery(QueryPoolHandle pool) {
    if (command_buffer_ == VK_NULL_HANDLE || !pool ||
        pool.get()->nativeHandle() == nullptr) {
        return;
    }
    const VkQueryPool query_pool =
        reinterpret_cast<VkQueryPool>(pool.get()->nativeHandle());
    if (active_query_pool_ != query_pool) {
        return;
    }
    vkCmdEndQuery(command_buffer_, query_pool, active_query_index_);
    active_query_pool_ = VK_NULL_HANDLE;
    active_query_index_ = 0;
}

void VulkanCommandBuffer::executeCommands(RecordedCommandsHandle commands) {
    if (command_buffer_ == VK_NULL_HANDLE || !commands ||
        commands.get()->nativeHandle() == nullptr) {
        return;
    }
    const VkCommandBuffer secondary = reinterpret_cast<VkCommandBuffer>(
        commands.get()->nativeHandle());
    vkCmdExecuteCommands(command_buffer_, 1, &secondary);
}

void VulkanCommandBuffer::setViewport(const Viewport& viewport) {
    if (command_buffer_ == VK_NULL_HANDLE) {
        return;
    }
    VkViewport vk_viewport{};
    vk_viewport.x = viewport.x;
    vk_viewport.y = viewport.y;
    vk_viewport.width = viewport.width;
    vk_viewport.height = viewport.height;
    vk_viewport.minDepth = viewport.min_depth;
    vk_viewport.maxDepth = viewport.max_depth;
    vkCmdSetViewport(command_buffer_, 0, 1, &vk_viewport);
}

void VulkanCommandBuffer::setViewports(
    std::span<const Viewport> viewports) {
    if (command_buffer_ == VK_NULL_HANDLE || viewports.empty()) {
        return;
    }
    std::vector<VkViewport> converted;
    converted.reserve(viewports.size());
    for (const Viewport& viewport : viewports) {
        VkViewport vk_viewport{};
        vk_viewport.x = viewport.x;
        vk_viewport.y = viewport.y;
        vk_viewport.width = viewport.width;
        vk_viewport.height = viewport.height;
        vk_viewport.minDepth = viewport.min_depth;
        vk_viewport.maxDepth = viewport.max_depth;
        converted.push_back(vk_viewport);
    }
    vkCmdSetViewport(command_buffer_, 0,
                     static_cast<uint32_t>(converted.size()),
                     converted.data());
}

void VulkanCommandBuffer::setScissor(const Rect2D& scissor) {
    if (command_buffer_ == VK_NULL_HANDLE) {
        return;
    }
    VkRect2D vk_scissor{};
    vk_scissor.offset.x = scissor.x;
    vk_scissor.offset.y = scissor.y;
    vk_scissor.extent.width = scissor.width;
    vk_scissor.extent.height = scissor.height;
    vkCmdSetScissor(command_buffer_, 0, 1, &vk_scissor);
}

void VulkanCommandBuffer::setStencilReference(uint32_t reference) {
    if (command_buffer_ == VK_NULL_HANDLE) {
        return;
    }
    vkCmdSetStencilReference(command_buffer_, VK_STENCIL_FACE_FRONT_AND_BACK,
                             reference);
}
void VulkanCommandBuffer::setScissors(
    std::span<const Rect2D> scissors) {
    if (command_buffer_ == VK_NULL_HANDLE || scissors.empty()) {
        return;
    }
    std::vector<VkRect2D> converted;
    converted.reserve(scissors.size());
    for (const Rect2D& scissor : scissors) {
        VkRect2D vk_scissor{};
        vk_scissor.offset.x = scissor.x;
        vk_scissor.offset.y = scissor.y;
        vk_scissor.extent.width = scissor.width;
        vk_scissor.extent.height = scissor.height;
        converted.push_back(vk_scissor);
    }
    vkCmdSetScissor(command_buffer_, 0,
                    static_cast<uint32_t>(converted.size()),
                    converted.data());
}

void VulkanCommandBuffer::debugMarkerBegin(const char* name,
                                           glm::vec4 color) {
    (void)name;
    (void)color;
}

void VulkanCommandBuffer::debugMarkerEnd() {}

EscapeHatch VulkanCommandBuffer::escapeHatch() noexcept {
    return EscapeHatch(reinterpret_cast<NativeCommandBuffer>(command_buffer_),
                       reinterpret_cast<NativeDevice>(device_));
}

}  // namespace loom::detail
