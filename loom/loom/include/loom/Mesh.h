#pragma once

#include <loom/Export.h>

#include <loom/BoundingBox.h>
#include <loom/ResourceHandle.h>

#include <cstddef>
#include <memory>

namespace loom {

namespace detail {
class ResourceFactory;
}

class LOOM_API Mesh {
public:
    ~Mesh();

    Mesh(Mesh&&) noexcept;
    // Move assignment would destroy an existing GPU-backed Impl outside the
    // renderer's deletion queue; it is intentionally disabled.
    Mesh& operator=(Mesh&&) noexcept = delete;

    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    const BoundingBox& localBounds() const noexcept;
    size_t vertexCount() const noexcept;
    size_t indexCount() const noexcept;

    const VertexLayout& vertexLayout() const noexcept;
    BufferHandle vertexBuffer() const noexcept;
    BufferHandle indexBuffer() const noexcept;

private:
    struct Impl;

    explicit Mesh(std::unique_ptr<Impl> impl) noexcept;

    friend class detail::ResourceFactory;

    std::unique_ptr<Impl> impl_;
};

}  // namespace loom
