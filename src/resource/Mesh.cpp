#include <loom/Mesh.h>

#include <loom/MeshData.h>
#include <loom/internal/ResourceFactory.h>

#include <utility>

namespace loom {

struct Mesh::Impl {
    BoundingBox local_bounds;
    size_t      vertex_count = 0;
    size_t      index_count = 0;
};

Mesh::Mesh(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}

Mesh::~Mesh() = default;

Mesh::Mesh(Mesh&&) noexcept = default;

Mesh& Mesh::operator=(Mesh&&) noexcept = default;

const BoundingBox& Mesh::localBounds() const noexcept {
    static const BoundingBox empty;
    return impl_ != nullptr ? impl_->local_bounds : empty;
}

size_t Mesh::vertexCount() const noexcept {
    return impl_ != nullptr ? impl_->vertex_count : 0;
}

size_t Mesh::indexCount() const noexcept {
    return impl_ != nullptr ? impl_->index_count : 0;
}

namespace detail {

Expected<std::unique_ptr<Mesh>, Error> ResourceFactory::makeMesh(
    const MeshData& data) {
    auto valid = data.validate();
    if (!valid) {
        return valid.error();
    }

    auto impl = std::make_unique<Mesh::Impl>();
    impl->local_bounds = data.local_bounds;
    impl->vertex_count =
        data.layout.stride == 0 ? 0 : data.vertex_data.size() / data.layout.stride;
    impl->index_count = data.indices.size();

    return std::unique_ptr<Mesh>(new Mesh(std::move(impl)));
}

}  // namespace detail

}  // namespace loom
