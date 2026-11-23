#pragma once

#include <cstdint>
#include <functional>

namespace loom::detail {

struct MeshGpuData {
    void*    vertex_buffer = nullptr;
    void*    index_buffer = nullptr;
    uint64_t vertex_bytes = 0;
    uint64_t index_bytes = 0;
    std::function<void()> destroy;
};

}  // namespace loom::detail
