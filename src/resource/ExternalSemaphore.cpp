#include <loom/internal/ExternalSemaphore.h>

#include <atomic>
#include <mutex>
#include <utility>

namespace loom {

struct ExternalSemaphore::Impl {
    std::atomic<NativeSemaphoreHandle> handle{nullptr};
    std::recursive_mutex mutex;
    std::function<void(uint64_t)> on_frame_submitted;
};

ExternalSemaphore::ExternalSemaphore(std::unique_ptr<Impl> impl) noexcept
    : impl_(std::move(impl)) {}

ExternalSemaphore::~ExternalSemaphore() = default;

ExternalSemaphore::ExternalSemaphore(ExternalSemaphore&&) noexcept = default;

ExternalSemaphore& ExternalSemaphore::operator=(ExternalSemaphore&&) noexcept = default;

Expected<ExternalSemaphore, Error> ExternalSemaphore::create(
    NativeSemaphoreHandle handle) {
    if (handle == nullptr) {
        return Error{Error::Code::VulkanCreationFailed,
                     "ExternalSemaphore::create received a null native semaphore "
                     "handle"};
    }

    auto impl = std::make_unique<Impl>();
    impl->handle.store(handle);
    return ExternalSemaphore(std::move(impl));
}

NativeSemaphoreHandle ExternalSemaphore::handle() const noexcept {
    return impl_ != nullptr ? impl_->handle.load() : nullptr;
}

void ExternalSemaphore::onFrameSubmitted(std::function<void(uint64_t)> callback) {
    if (impl_ == nullptr) {
        return;
    }
    std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
    impl_->on_frame_submitted = std::move(callback);
}

void ExternalSemaphore::notifyFrameSubmitted(uint64_t timeline_value) {
    if (impl_ == nullptr) {
        return;
    }

    std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
    if (impl_->handle.load() == nullptr) {
        return;
    }
    if (impl_->on_frame_submitted) {
        impl_->on_frame_submitted(timeline_value);
    }
}

void ExternalSemaphore::notifyDestroyed() {
    if (impl_ == nullptr) {
        return;
    }
    impl_->handle.store(nullptr);
    std::lock_guard<std::recursive_mutex> lock(impl_->mutex);
    impl_->on_frame_submitted = nullptr;
}

}  // namespace loom
