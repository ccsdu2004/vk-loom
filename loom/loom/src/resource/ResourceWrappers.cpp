#include <loom/BufferView.h>
#include <loom/QueryPool.h>
#include <loom/RecordedCommands.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>

// Pimpl definitions for the lightweight resource wrappers. Keeping the state in
// the implementation unit keeps std::string / std::function off the ABI
// boundary (see doc/17-LOOM-ABI-POLICY.md §9).
namespace loom {

// --- BufferView -------------------------------------------------------------

struct BufferView::Impl {
    std::string           name;
    TexelBufferType       type = TexelBufferType::Uniform;
    TextureFormat         format = TextureFormat::RGBA8_UNORM;
    void*                 native = nullptr;
    std::function<void()> destroy;

    ~Impl() {
        if (destroy) {
            destroy();
        }
    }
};

BufferView::BufferView() : impl_(std::make_unique<Impl>()) {}

BufferView::BufferView(std::string name) : impl_(std::make_unique<Impl>()) {
    impl_->name = std::move(name);
}

BufferView::~BufferView() = default;

const std::string& BufferView::name() const noexcept { return impl_->name; }

TexelBufferType BufferView::type() const noexcept { return impl_->type; }

void BufferView::setType(TexelBufferType type) noexcept { impl_->type = type; }

TextureFormat BufferView::format() const noexcept { return impl_->format; }

void BufferView::setFormat(TextureFormat format) noexcept {
    impl_->format = format;
}

void* BufferView::nativeHandle() const noexcept { return impl_->native; }

void BufferView::setNativeHandle(void* native) noexcept {
    impl_->native = native;
}

void BufferView::setDestroy(std::function<void()> destroy) {
    impl_->destroy = std::move(destroy);
}

// --- QueryPool --------------------------------------------------------------

struct QueryPool::Impl {
    std::string           name;
    QueryType             type = QueryType::Occlusion;
    std::uint32_t         count = 0;
    std::uint32_t         values_per_query = 1;
    void*                 native = nullptr;
    std::function<void()> destroy;

    ~Impl() {
        if (destroy) {
            destroy();
        }
    }
};

QueryPool::QueryPool() : impl_(std::make_unique<Impl>()) {}

QueryPool::QueryPool(std::string name) : impl_(std::make_unique<Impl>()) {
    impl_->name = std::move(name);
}

QueryPool::~QueryPool() = default;

const std::string& QueryPool::name() const noexcept { return impl_->name; }

QueryType QueryPool::type() const noexcept { return impl_->type; }

void QueryPool::setType(QueryType type) noexcept { impl_->type = type; }

std::uint32_t QueryPool::count() const noexcept { return impl_->count; }

void QueryPool::setCount(std::uint32_t count) noexcept {
    impl_->count = count;
}

std::uint32_t QueryPool::valuesPerQuery() const noexcept {
    return impl_->values_per_query;
}

void QueryPool::setValuesPerQuery(std::uint32_t count) noexcept {
    impl_->values_per_query = count;
}

void* QueryPool::nativeHandle() const noexcept { return impl_->native; }

void QueryPool::setNativeHandle(void* native) noexcept {
    impl_->native = native;
}

void QueryPool::setDestroy(std::function<void()> destroy) {
    impl_->destroy = std::move(destroy);
}

// --- RecordedCommands -------------------------------------------------------

struct RecordedCommands::Impl {
    std::string           name;
    void*                 native = nullptr;
    std::function<void()> destroy;

    ~Impl() {
        if (destroy) {
            destroy();
        }
    }
};

RecordedCommands::RecordedCommands() : impl_(std::make_unique<Impl>()) {}

RecordedCommands::RecordedCommands(std::string name)
    : impl_(std::make_unique<Impl>()) {
    impl_->name = std::move(name);
}

RecordedCommands::~RecordedCommands() = default;

const std::string& RecordedCommands::name() const noexcept {
    return impl_->name;
}

void* RecordedCommands::nativeHandle() const noexcept { return impl_->native; }

void RecordedCommands::setNativeHandle(void* native) noexcept {
    impl_->native = native;
}

void RecordedCommands::setDestroy(std::function<void()> destroy) {
    impl_->destroy = std::move(destroy);
}

}  // namespace loom
