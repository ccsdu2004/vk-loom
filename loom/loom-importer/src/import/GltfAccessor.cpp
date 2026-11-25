#include "GltfAccessor.h"

#include <cstring>

#include <tiny_gltf.h>

namespace loom::detail::gltf {

Expected<AccessorView, Error> makeAccessorView(const tinygltf::Model& model,
                                               int accessor_index) {
    if (accessor_index < 0 ||
        static_cast<size_t>(accessor_index) >= model.accessors.size()) {
        return Error{Error::Code::MeshImportFailed,
                     "importGLTF: accessor index is out of range"};
    }
    const tinygltf::Accessor& accessor =
        model.accessors[static_cast<size_t>(accessor_index)];
    if (accessor.sparse.isSparse) {
        return Error{Error::Code::NotImplemented,
                     "importGLTF: sparse accessors are not supported"};
    }
    if (accessor.bufferView < 0 ||
        static_cast<size_t>(accessor.bufferView) >= model.bufferViews.size()) {
        return Error{Error::Code::MeshImportFailed,
                     "importGLTF: accessor has no valid buffer view"};
    }
    const tinygltf::BufferView& view =
        model.bufferViews[static_cast<size_t>(accessor.bufferView)];
    if (view.buffer < 0 ||
        static_cast<size_t>(view.buffer) >= model.buffers.size()) {
        return Error{Error::Code::MeshImportFailed,
                     "importGLTF: buffer view has no valid buffer"};
    }

    AccessorView result;
    result.count = accessor.count;
    result.component_type = accessor.componentType;
    result.type = accessor.type;
    result.normalized = accessor.normalized;
    result.component_size = static_cast<size_t>(
        tinygltf::GetComponentSizeInBytes(
            static_cast<uint32_t>(accessor.componentType)));
    result.component_count = static_cast<size_t>(
        tinygltf::GetNumComponentsInType(static_cast<uint32_t>(accessor.type)));
    if (result.component_size == 0 || result.component_count == 0) {
        return Error{Error::Code::MeshImportFailed,
                     "importGLTF: accessor has an unsupported format"};
    }
    result.element_size = result.component_size * result.component_count;
    result.stride = view.byteStride == 0 ? result.element_size
                                         : view.byteStride;
    if (result.stride < result.element_size) {
        return Error{Error::Code::MeshImportFailed,
                     "importGLTF: buffer view stride is too small"};
    }

    const tinygltf::Buffer& buffer =
        model.buffers[static_cast<size_t>(view.buffer)];
    const size_t offset = view.byteOffset + accessor.byteOffset;
    if (offset > buffer.data.size()) {
        return Error{Error::Code::MeshImportFailed,
                     "importGLTF: accessor offset is outside the buffer"};
    }
    if (result.count > 0) {
        const size_t last = offset + (result.count - 1) * result.stride +
                            result.element_size;
        if (last > buffer.data.size()) {
            return Error{Error::Code::MeshImportFailed,
                         "importGLTF: accessor data is truncated"};
        }
    }
    result.data = reinterpret_cast<const std::byte*>(buffer.data.data()) +
                  offset;
    return result;
}

float readComponent(const AccessorView& view, const std::byte* element,
                    size_t component) {
    const std::byte* source = element + component * view.component_size;
    switch (view.component_type) {
        case TINYGLTF_COMPONENT_TYPE_FLOAT: {
            float value = 0.0f;
            std::memcpy(&value, source, sizeof(value));
            return value;
        }
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE: {
            uint8_t value = 0;
            std::memcpy(&value, source, sizeof(value));
            return view.normalized ? static_cast<float>(value) / 255.0f
                                   : static_cast<float>(value);
        }
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: {
            uint16_t value = 0;
            std::memcpy(&value, source, sizeof(value));
            return view.normalized ? static_cast<float>(value) / 65535.0f
                                   : static_cast<float>(value);
        }
        default:
            return 0.0f;
    }
}

uint32_t readIndex(const AccessorView& view, size_t index) {
    const std::byte* source = view.data + index * view.stride;
    switch (view.component_type) {
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE: {
            uint8_t value = 0;
            std::memcpy(&value, source, sizeof(value));
            return value;
        }
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: {
            uint16_t value = 0;
            std::memcpy(&value, source, sizeof(value));
            return value;
        }
        case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT: {
            uint32_t value = 0;
            std::memcpy(&value, source, sizeof(value));
            return value;
        }
        default:
            return 0;
    }
}

}  // namespace loom::detail::gltf
