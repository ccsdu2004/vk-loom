#include <loom/policy/CommandPoolPolicy.h>

#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>

namespace loom {
namespace {

class TokenTracker {
public:
    Expected<CommandPoolToken, Error> acquire(uint32_t frame_index) {
        std::lock_guard<std::mutex> lock(mutex_);
        const CommandPoolToken token = next_token_++;

        Entry entry;
        entry.frame_index = frame_index;
        entry.owner = std::this_thread::get_id();
        entries_[token] = entry;
        return token;
    }

    void markSubmitted(CommandPoolToken token, uint64_t retire_value) noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = entries_.find(token);
        if (it == entries_.end()) {
            return;
        }
        it->second.submitted = true;
        it->second.retire_value = retire_value;
    }

    Expected<void, Error> reset(CommandPoolToken token,
                                uint64_t gpu_timeline_value) {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = entries_.find(token);
        if (it == entries_.end()) {
            return Error{Error::Code::CommandPoolInUse,
                         "CommandPoolPolicy::reset: unknown token " +
                             std::to_string(token)};
        }
        if (it->second.owner != std::this_thread::get_id()) {
            return Error{Error::Code::CommandPoolInUse,
                         "CommandPoolPolicy::reset: token " +
                             std::to_string(token) +
                             " belongs to another thread"};
        }
        if (!it->second.submitted) {
            return Error{Error::Code::CommandPoolInUse,
                         "CommandPoolPolicy::reset: token " +
                             std::to_string(token) +
                             " has not been submitted"};
        }
        if (gpu_timeline_value < it->second.retire_value) {
            return Error{Error::Code::CommandPoolInUse,
                         "CommandPoolPolicy::reset: GPU has not consumed token " +
                             std::to_string(token)};
        }

        it->second.submitted = false;
        it->second.retire_value = 0;
        return {};
    }

    void release(CommandPoolToken token) noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        entries_.erase(token);
    }

private:
    struct Entry {
        uint32_t        frame_index = 0;
        uint64_t        retire_value = 0;
        std::thread::id owner;
        bool            submitted = false;
    };

    std::mutex                                mutex_;
    CommandPoolToken                          next_token_ = 1;
    std::unordered_map<CommandPoolToken, Entry> entries_;
};

class CommandPool final : public CommandPoolPolicy {
public:
    explicit CommandPool(const char* name) noexcept : name_(name) {}

    const char* name() const noexcept override;
    Expected<CommandPoolToken, Error> acquire(uint32_t frame_index) override;
    void markSubmitted(CommandPoolToken token,
                       uint64_t retire_value) noexcept override;
    Expected<void, Error> reset(CommandPoolToken token,
                                uint64_t gpu_timeline_value) override;
    void release(CommandPoolToken token) noexcept override;

private:
    const char*  name_;
    TokenTracker tracker_;
};

const char* CommandPool::name() const noexcept {
    return name_;
}

Expected<CommandPoolToken, Error> CommandPool::acquire(uint32_t frame_index) {
    return tracker_.acquire(frame_index);
}

void CommandPool::markSubmitted(CommandPoolToken token,
                                uint64_t retire_value) noexcept {
    tracker_.markSubmitted(token, retire_value);
}

Expected<void, Error> CommandPool::reset(CommandPoolToken token,
                                         uint64_t gpu_timeline_value) {
    return tracker_.reset(token, gpu_timeline_value);
}

void CommandPool::release(CommandPoolToken token) noexcept {
    tracker_.release(token);
}

}  // namespace

std::unique_ptr<CommandPoolPolicy> createPerFrameCommandPool() {
    return std::make_unique<CommandPool>("PerFrameCommandPool");
}

std::unique_ptr<CommandPoolPolicy> createPerThreadCommandPool() {
    return std::make_unique<CommandPool>("PerThreadCommandPool");
}

std::unique_ptr<CommandPoolPolicy> createPerPassCommandPool() {
    return std::make_unique<CommandPool>("PerPassCommandPool");
}

}  // namespace loom
