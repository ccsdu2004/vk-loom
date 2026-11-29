#include <loom/policy/CommandPoolPolicy.h>

#include "CommandPoolPoliciesInternal.h"

#include "device/VulkanContext.h"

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

class CommandPool final : public CommandPoolPolicy,
                          public loom::detail::VulkanCommandPoolPolicy {
public:
    explicit CommandPool(const char* name) noexcept : name_(name) {}
    ~CommandPool() override;

    const char* name() const noexcept override;
    Expected<CommandPoolToken, Error> acquire(uint32_t frame_index) override;
    void markSubmitted(CommandPoolToken token,
                       uint64_t retire_value) noexcept override;
    Expected<void, Error> reset(CommandPoolToken token,
                                uint64_t gpu_timeline_value) override;
    void release(CommandPoolToken token) noexcept override;

    bool initialize(VkDevice device, uint32_t queue_family) override;
    VkCommandPool pool(CommandPoolToken token) const noexcept override;
    VkCommandBuffer commandBuffer(
        CommandPoolToken token) const noexcept override;

private:
    struct GpuPool {
        VkCommandPool   pool = VK_NULL_HANDLE;
        VkCommandBuffer command_buffer = VK_NULL_HANDLE;
    };

    const char*  name_;
    TokenTracker tracker_;
    VkDevice     device_ = VK_NULL_HANDLE;
    uint32_t     queue_family_ = 0;
    mutable std::mutex pools_mutex_;
    std::unordered_map<CommandPoolToken, GpuPool> pools_;
};

CommandPool::~CommandPool() {
    std::unordered_map<CommandPoolToken, GpuPool> pools;
    {
        std::lock_guard<std::mutex> lock(pools_mutex_);
        pools.swap(pools_);
    }
    if (device_ != VK_NULL_HANDLE) {
        for (auto& [token, gpu_pool] : pools) {
            (void)token;
            if (gpu_pool.pool != VK_NULL_HANDLE) {
                vkDestroyCommandPool(device_, gpu_pool.pool, nullptr);
            }
        }
    }
}

const char* CommandPool::name() const noexcept {
    return name_;
}

bool CommandPool::initialize(VkDevice device, uint32_t queue_family) {
    device_ = device;
    queue_family_ = queue_family;
    return device_ != VK_NULL_HANDLE;
}

VkCommandPool CommandPool::pool(CommandPoolToken token) const noexcept {
    std::lock_guard<std::mutex> lock(pools_mutex_);
    auto found = pools_.find(token);
    return found == pools_.end() ? VK_NULL_HANDLE : found->second.pool;
}

VkCommandBuffer CommandPool::commandBuffer(
    CommandPoolToken token) const noexcept {
    std::lock_guard<std::mutex> lock(pools_mutex_);
    auto found = pools_.find(token);
    return found == pools_.end() ? VK_NULL_HANDLE
                                 : found->second.command_buffer;
}

Expected<CommandPoolToken, Error> CommandPool::acquire(uint32_t frame_index) {
    auto token = tracker_.acquire(frame_index);
    if (!token) {
        return token.error();
    }
    if (device_ == VK_NULL_HANDLE) {
        return token;
    }

    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool_info.queueFamilyIndex = queue_family_;

    GpuPool gpu_pool;
    VkResult result = vkCreateCommandPool(device_, &pool_info, nullptr,
                                          &gpu_pool.pool);
    if (result != VK_SUCCESS) {
        tracker_.release(*token);
        return Error{Error::Code::VulkanCreationFailed,
                     "CommandPool::acquire: vkCreateCommandPool failed"};
    }

    VkCommandBufferAllocateInfo allocate_info{};
    allocate_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocate_info.commandPool = gpu_pool.pool;
    allocate_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocate_info.commandBufferCount = 1;
    result = vkAllocateCommandBuffers(device_, &allocate_info,
                                      &gpu_pool.command_buffer);
    if (result != VK_SUCCESS) {
        vkDestroyCommandPool(device_, gpu_pool.pool, nullptr);
        tracker_.release(*token);
        return Error{Error::Code::VulkanCreationFailed,
                     "CommandPool::acquire: vkAllocateCommandBuffers failed"};
    }

    {
        std::lock_guard<std::mutex> lock(pools_mutex_);
        pools_[*token] = gpu_pool;
    }
    return token;
}

void CommandPool::markSubmitted(CommandPoolToken token,
                                uint64_t retire_value) noexcept {
    tracker_.markSubmitted(token, retire_value);
}

Expected<void, Error> CommandPool::reset(CommandPoolToken token,
                                         uint64_t gpu_timeline_value) {
    auto reset = tracker_.reset(token, gpu_timeline_value);
    if (!reset) {
        return reset.error();
    }

    // Hold the lock across the reset so a concurrent release() cannot destroy
    // the pool between lookup and vkResetCommandPool.
    std::lock_guard<std::mutex> lock(pools_mutex_);
    auto found = pools_.find(token);
    if (found != pools_.end() && found->second.pool != VK_NULL_HANDLE) {
        if (vkResetCommandPool(device_, found->second.pool, 0) != VK_SUCCESS) {
            return Error{Error::Code::CommandPoolInUse,
                         "CommandPool::reset: vkResetCommandPool failed"};
        }
    }
    return {};
}

void CommandPool::release(CommandPoolToken token) noexcept {
    GpuPool gpu_pool;
    bool    found_pool = false;
    {
        std::lock_guard<std::mutex> lock(pools_mutex_);
        auto found = pools_.find(token);
        if (found != pools_.end()) {
            gpu_pool = found->second;
            pools_.erase(found);
            found_pool = true;
        }
    }
    if (found_pool && gpu_pool.pool != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device_, gpu_pool.pool, nullptr);
    }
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

namespace detail {

VulkanCommandPoolPolicy* asVulkanCommandPoolPolicy(
    CommandPoolPolicy& policy) noexcept {
    return dynamic_cast<VulkanCommandPoolPolicy*>(&policy);
}

}  // namespace detail

namespace detail {

void VulkanCommandPoolPolicy::attachPolicyServices(
    const PolicyServices& services) {
    if (services.context != nullptr) {
        (void)initialize(services.context->device(),
                         services.context->graphicsQueueFamily());
    }
}

void VulkanCommandPoolPolicy::detachPolicyServices() noexcept {}

}  // namespace detail

}  // namespace loom
