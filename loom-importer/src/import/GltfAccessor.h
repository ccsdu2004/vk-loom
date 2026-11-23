#pragma once

#include <loom/Error.h>

#include <cstddef>
#include <cstdint>

namespace tinygltf {
class Model;
}

namespace loom::detail::gltf {

struct AccessorView {
    const std::byte* data = nullptr;
    std::size_t      stride = 0;
    std::size_t      count = 0;
    int              component_type = 0;
    int              type = 0;
    bool             normalized = false;
    std::size_t      component_count = 0;
    std::size_t      component_size = 0;
    std::size_t      element_size = 0;
};

Expected<AccessorView, Error> makeAccessorView(const tinygltf::Model& model,
                                               int accessor_index);

float readComponent(const AccessorView& view, const std::byte* element,
                    std::size_t component);

uint32_t readIndex(const AccessorView& view, std::size_t index);

}  // namespace loom::detail::gltf
