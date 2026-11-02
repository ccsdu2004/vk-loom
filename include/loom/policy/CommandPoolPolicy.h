#pragma once

#include <loom/Error.h>

#include <cstdint>
#include <memory>

namespace loom {

using CommandPoolToken = uint64_t;

inline constexpr CommandPoolToken kInvalidCommandPoolToken = 0;

class CommandPoolPolicy {
public:
    virtual ~CommandPoolPolicy() = default;

    virtual const char* name() const noexcept = 0;

    virtual Expected<CommandPoolToken, Error> acquire(uint32_t frame_index) = 0;
    virtual void markSubmitted(CommandPoolToken token,
                               uint64_t retire_value) noexcept = 0;
    virtual Expected<void, Error> reset(CommandPoolToken token,
                                        uint64_t gpu_timeline_value) = 0;
    virtual void release(CommandPoolToken token) noexcept = 0;
};

std::unique_ptr<CommandPoolPolicy> createPerFrameCommandPool();
std::unique_ptr<CommandPoolPolicy> createPerThreadCommandPool();
std::unique_ptr<CommandPoolPolicy> createPerPassCommandPool();

}  // namespace loom
