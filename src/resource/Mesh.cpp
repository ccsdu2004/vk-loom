#include <loom/Mesh.h>

#include <loom/MeshData.h>
#include <loom/internal/Buffer.h>
#include <loom/internal/ResourceFactory.h>

#include <utility>

namespace loom {

struct Mesh::Impl {
    ~Impl() {
        if (gpu.destroy) {
            gpu.destroy();
        }
    }

    BoundingBox          local_bounds;
    size_t               vertex_count = 0;
    size_t               index_count = 0;
    VertexLayout         layout;
    detail::MeshGpuData  gpu;
    std::unique_ptr<Buffer> vertex_buffer;
    std::unique_ptr<Buffer> index_buffer;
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

const VertexLayout& Mesh::vertexLayout() const noexcept {
    static const VertexLayout empty{};
    return impl_ != nullptr ? impl_->layout : empty;
}

BufferHandle Mesh::vertexBuffer() const noexcept {
    if (impl_ == nullptr || impl_->vertex_buffer == nullptr) {
        return {};
    }
    const BorrowedResource<Buffer> borrowed(impl_->vertex_buffer.get());
    return BufferHandle(borrowed);
}

BufferHandle Mesh::indexBuffer() const noexcept {
    if (impl_ == nullptr || impl_->index_buffer == nullptr) {
        return {};
    }
    const BorrowedResource<Buffer> borrowed(impl_->index_buffer.get());
    return BufferHandle(borrowed);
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
    impl->layout = data.layout;
    impl->vertex_count =
        data.layout.stride == 0 ? 0 : data.vertex_data.size() / data.layout.stride;
    impl->index_count = data.indices.size();

    return std::unique_ptr<Mesh>(new Mesh(std::move(impl)));
}

void ResourceFactory::attachMeshGpuData(Mesh& mesh, MeshGpuData data) {
    if (mesh.impl_ == nullptr) {
        return;
    }
    if (mesh.impl_->gpu.destroy) {
        mesh.impl_->gpu.destroy();
    }
    mesh.impl_->vertex_buffer.reset();
    mesh.impl_->index_buffer.reset();

    mesh.impl_->gpu = std::move(data);
    if (mesh.impl_->gpu.vertex_buffer != nullptr) {
        mesh.impl_->vertex_buffer = std::make_unique<Buffer>(
            "mesh-vertex", mesh.impl_->gpu.vertex_buffer);
    }
    if (mesh.impl_->gpu.index_buffer != nullptr) {
        mesh.impl_->index_buffer = std::make_unique<Buffer>(
            "mesh-index", mesh.impl_->gpu.index_buffer);
    }
}

const MeshGpuData& ResourceFactory::meshGpuData(const Mesh& mesh) {
    static const MeshGpuData empty;
    return mesh.impl_ != nullptr ? mesh.impl_->gpu : empty;
}

}  // namespace detail

}  // namespace loom
