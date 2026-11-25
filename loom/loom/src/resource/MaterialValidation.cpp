#include "loom/internal/MaterialValidation.h"

#include <algorithm>
#include <set>

namespace loom::detail {

Expected<void, Error> validateMaterialDesc(const MaterialDesc& desc) {
    const bool has_compute = !desc.compute_shader.empty();
    if (has_compute) {
        if (!desc.input_attachments.empty()) {
            return Error{Error::Code::InvalidMaterialBinding,
                         "create_material: compute materials cannot declare "
                         "input attachments"};
        }
        if (!desc.vertex_shader.empty() || !desc.fragment_shader.empty() ||
            !desc.geometry_shader.empty() ||
            !desc.tessellation_control_shader.empty() ||
            !desc.tessellation_evaluation_shader.empty()) {
            return Error{Error::Code::InvalidMaterialBinding,
                         "create_material: a compute material cannot declare "
                         "graphics shader stages"};
        }
    } else {
        if (desc.vertex_shader.empty() || desc.fragment_shader.empty()) {
            return Error{Error::Code::InvalidMaterialMissingShader,
                         "create_material: vertex_shader and fragment_shader "
                         "are required"};
        }
        const bool has_tessellation_control =
            !desc.tessellation_control_shader.empty();
        const bool has_tessellation_evaluation =
            !desc.tessellation_evaluation_shader.empty();
        if (has_tessellation_control != has_tessellation_evaluation) {
            return Error{Error::Code::InvalidMaterialMissingShader,
                         "create_material: tessellation_control_shader and "
                         "tessellation_evaluation_shader must be provided "
                         "together"};
        }
        if (desc.patch_control_points == 0) {
            return Error{
                Error::Code::InvalidMaterialBinding,
                "create_material: patch_control_points must be non-zero"};
        }
    }

    std::set<uint32_t> declared;
    for (const UniformBufferDesc& uniform : desc.uniform_buffers) {
        if (!declared.insert(uniform.binding).second) {
            return Error{Error::Code::InvalidMaterialDuplicateBinding,
                         "create_material: duplicate uniform buffer binding"};
        }
    }
    for (const StorageBufferDesc& storage : desc.storage_buffers) {
        if (!declared.insert(storage.binding).second) {
            return Error{Error::Code::InvalidMaterialDuplicateBinding,
                         "create_material: duplicate storage buffer binding"};
        }
    }
    for (const UniformTexelBufferDesc& texel : desc.uniform_texel_buffers) {
        if (!declared.insert(texel.binding).second) {
            return Error{Error::Code::InvalidMaterialDuplicateBinding,
                         "create_material: duplicate uniform texel buffer "
                         "binding"};
        }
    }
    for (const StorageTexelBufferDesc& texel : desc.storage_texel_buffers) {
        if (!declared.insert(texel.binding).second) {
            return Error{Error::Code::InvalidMaterialDuplicateBinding,
                         "create_material: duplicate storage texel buffer "
                         "binding"};
        }
    }
    for (const ImageViewDesc& image : desc.image_views) {
        if (!declared.insert(image.binding).second) {
            return Error{Error::Code::InvalidMaterialDuplicateBinding,
                         "create_material: duplicate image view binding"};
        }
    }
    for (const InputAttachmentDesc& input : desc.input_attachments) {
        if (!declared.insert(input.binding).second) {
            return Error{Error::Code::InvalidMaterialDuplicateBinding,
                         "create_material: duplicate input attachment binding"};
        }
    }
    for (const StorageImageDesc& image : desc.storage_images) {
        if (!declared.insert(image.binding).second) {
            return Error{Error::Code::InvalidMaterialDuplicateBinding,
                         "create_material: duplicate storage image binding"};
        }
    }

    for (const PushConstantRangeDesc& range : desc.push_constants) {
        if (range.size == 0) {
            return Error{Error::Code::InvalidMaterialBinding,
                         "create_material: push constant range has zero size"};
        }
    }

    if (desc.item_transform_buffer_binding >= 0) {
        bool declared = false;
        for (const StorageBufferDesc& storage : desc.storage_buffers) {
            if (storage.binding ==
                static_cast<uint32_t>(desc.item_transform_buffer_binding)) {
                declared = true;
                break;
            }
        }
        if (!declared) {
            return Error{Error::Code::InvalidMaterialBinding,
                         "create_material: item_transform_buffer_binding must "
                         "be declared in storage_buffers"};
        }
    }

    return {};
}

}  // namespace loom::detail
