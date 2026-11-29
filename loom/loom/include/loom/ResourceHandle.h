#pragma once

#include <loom/Export.h>

#include <loom/Predef.h>
#include <loom/policy/LifetimePolicy.h>

#include <functional>
#include <memory>
#include <utility>
#include <variant>

namespace loom {

namespace detail {

struct LOOM_API LifetimeHandle {
    LifetimeToken token = kInvalidLifetimeToken;
    bool          managed = false;
};

LOOM_API LifetimeHandle acquireLifetimeHandle(
    const std::weak_ptr<ResourceManager>& manager);

LOOM_API Expected<void, Error> retireLifetimeHandle(
    const std::weak_ptr<ResourceManager>& manager, LifetimeHandle handle,
    std::function<void()> deleter, bool defer_manual);

}  // namespace detail

template <typename T>
class ResourceView {
public:
    ResourceView() noexcept = default;
    ResourceView(const OwnedResource<T>& owner) noexcept;
    ResourceView(const BorrowedResource<T>& borrowed) noexcept;
    ResourceView(const SharedResource<T>& shared) noexcept;

    T* get() const noexcept { return handle_; }
    explicit operator bool() const noexcept { return handle_ != nullptr; }

private:
    T* handle_ = nullptr;
};

template <typename T>
class OwnedResource {
public:
    OwnedResource() noexcept = default;
    ~OwnedResource() { release(true); }

    OwnedResource(OwnedResource&& other) noexcept
        : manager_(std::move(other.manager_)),
          handle_(other.handle_),
          deleter_(std::move(other.deleter_)),
          lifetime_(other.lifetime_) {
        other.handle_ = nullptr;
        other.lifetime_ = {};
    }

    OwnedResource& operator=(OwnedResource&& other) noexcept {
        if (this != &other) {
            release(false);
            manager_ = std::move(other.manager_);
            handle_ = other.handle_;
            deleter_ = std::move(other.deleter_);
            lifetime_ = other.lifetime_;
            other.handle_ = nullptr;
            other.lifetime_ = {};
        }
        return *this;
    }

    OwnedResource(const OwnedResource&) = delete;
    OwnedResource& operator=(const OwnedResource&) = delete;

    T* get() const noexcept { return handle_; }
    T* operator->() const noexcept { return handle_; }
    ResourceView<T> view() const noexcept { return ResourceView<T>(*this); }
    explicit operator bool() const noexcept { return handle_ != nullptr; }

private:
    friend class ResourceManager;

    OwnedResource(std::weak_ptr<ResourceManager> manager,
                  T* handle,
                  std::function<void()> deleter,
                  detail::LifetimeHandle lifetime) noexcept
        : manager_(std::move(manager)),
          handle_(handle),
          deleter_(std::move(deleter)),
          lifetime_(lifetime) {}

    void release(bool defer_manual) noexcept {
        if (handle_ == nullptr) {
            return;
        }
        if (deleter_) {
            (void)detail::retireLifetimeHandle(manager_, lifetime_,
                                               std::move(deleter_),
                                               defer_manual);
        }
        handle_ = nullptr;
        lifetime_ = {};
    }

    std::weak_ptr<ResourceManager> manager_;
    T* handle_ = nullptr;
    std::function<void()> deleter_;
    detail::LifetimeHandle lifetime_;
};

template <typename T>
class BorrowedResource {
public:
    explicit BorrowedResource(T* external,
                              std::function<void()> on_release = {})
        : handle_(external), on_release_(std::move(on_release)) {}

    ~BorrowedResource() { release(); }

    BorrowedResource(const BorrowedResource&) = delete;
    BorrowedResource& operator=(const BorrowedResource&) = delete;

    BorrowedResource(BorrowedResource&& other) noexcept
        : handle_(other.handle_), on_release_(std::move(other.on_release_)) {
        other.handle_ = nullptr;
        other.on_release_ = nullptr;
    }

    BorrowedResource& operator=(BorrowedResource&& other) noexcept {
        if (this != &other) {
            release();
            handle_ = other.handle_;
            on_release_ = std::move(other.on_release_);
            other.handle_ = nullptr;
            other.on_release_ = nullptr;
        }
        return *this;
    }

    T* get() const noexcept { return handle_; }

private:
    void release() noexcept {
        if (on_release_) {
            std::function<void()> callback = std::move(on_release_);
            on_release_ = nullptr;
            callback();
        }
        handle_ = nullptr;
    }

    T* handle_ = nullptr;
    std::function<void()> on_release_;
};

template <typename T>
class SharedResource {
public:
    explicit SharedResource(std::shared_ptr<T> handle) : handle_(std::move(handle)) {}

    std::shared_ptr<T> get() const noexcept { return handle_; }

private:
    std::shared_ptr<T> handle_;
};

template <typename T>
ResourceView<T>::ResourceView(const OwnedResource<T>& owner) noexcept
    : handle_(owner.get()) {}

template <typename T>
ResourceView<T>::ResourceView(const BorrowedResource<T>& borrowed) noexcept
    : handle_(borrowed.get()) {}

template <typename T>
ResourceView<T>::ResourceView(const SharedResource<T>& shared) noexcept
    : handle_(shared.get().get()) {}

using MeshOwner     = OwnedResource<Mesh>;
using MaterialOwner = OwnedResource<Material>;
using PipelineOwner = OwnedResource<Pipeline>;
using TextureOwner   = OwnedResource<Texture>;
using BufferOwner     = OwnedResource<Buffer>;
using BufferViewOwner = OwnedResource<BufferView>;
using QueryPoolOwner  = OwnedResource<QueryPool>;
using RecordedCommandsOwner = OwnedResource<RecordedCommands>;

using MeshHandle      = ResourceView<Mesh>;
using MaterialHandle  = ResourceView<Material>;
using PipelineHandle  = ResourceView<Pipeline>;
using TextureHandle   = ResourceView<Texture>;
using BufferHandle    = ResourceView<Buffer>;
using BufferViewHandle = ResourceView<BufferView>;
using QueryPoolHandle = ResourceView<QueryPool>;
using RecordedCommandsHandle = ResourceView<RecordedCommands>;

using ResourceHandle = std::variant<TextureHandle, BufferHandle>;

}  // namespace loom
