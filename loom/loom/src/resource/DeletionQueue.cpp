#include <loom/DeletionQueue.h>

#include <algorithm>
#include <atomic>
#include <deque>
#include <limits>
#include <memory>
#include <mutex>
#include <utility>

namespace loom {

struct DeletionQueue::Impl {
    struct Entry {
        uint64_t retire_value;
        std::function<void()> deleter;
    };

    mutable std::mutex mutex;
    // Recursive so a deleter may call process() again (for example through a
    // resource destructor) without deadlocking.
    std::recursive_mutex process_mutex;
    std::deque<Entry> entries;
    std::atomic<uint64_t> current_retire_value{0};
};

DeletionQueue::DeletionQueue() : impl_(std::make_unique<Impl>()) {}

DeletionQueue::~DeletionQueue() {
    // Drain remaining entries; a standalone queue must not silently leak
    // deleters whose retire value was never reached.
    if (impl_ != nullptr) {
        process(std::numeric_limits<uint64_t>::max());
    }
}

void DeletionQueue::push(std::function<void()> deleter) {
    push(impl_->current_retire_value.load(), std::move(deleter));
}

void DeletionQueue::push(uint64_t retire_value, std::function<void()> deleter) {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->entries.push_back(Impl::Entry{retire_value, std::move(deleter)});
}

void DeletionQueue::process(uint64_t gpu_timeline_value) {
    std::lock_guard<std::recursive_mutex> process_lock(impl_->process_mutex);

    // A deleter may push new entries (which may already be due). Loop until
    // no due entries remain so a single process() call leaves the queue
    // consistent.
    while (true) {
        std::deque<Impl::Entry> due;
        {
            std::lock_guard<std::mutex> lock(impl_->mutex);
            auto it = impl_->entries.begin();
            while (it != impl_->entries.end()) {
                if (it->retire_value <= gpu_timeline_value) {
                    due.push_back(std::move(*it));
                    it = impl_->entries.erase(it);
                } else {
                    ++it;
                }
            }
        }

        if (due.empty()) {
            return;
        }
        std::stable_sort(due.begin(), due.end(),
                         [](const Impl::Entry& lhs, const Impl::Entry& rhs) {
                             return lhs.retire_value < rhs.retire_value;
                         });
        for (Impl::Entry& entry : due) {
            if (entry.deleter) {
                entry.deleter();
            }
        }
    }
}

std::size_t DeletionQueue::size() const noexcept {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->entries.size();
}

uint64_t DeletionQueue::currentRetireValue() const noexcept {
    return impl_->current_retire_value.load();
}

void DeletionQueue::setCurrentRetireValue(uint64_t value) noexcept {
    impl_->current_retire_value.store(value);
}

}  // namespace loom
