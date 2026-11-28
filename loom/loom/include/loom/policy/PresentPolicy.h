#pragma once

#include <loom/Export.h>

#include <cstdint>
#include <memory>
#include <span>

namespace loom {

enum class PresentMode : uint8_t {
    Fifo,
    FifoRelaxed,
    Mailbox,
    Immediate,
};

class LOOM_API PresentPolicy {
public:
    virtual ~PresentPolicy() = default;

    virtual const char* name() const noexcept = 0;

    virtual PresentMode preferredMode() const noexcept = 0;
    virtual PresentMode resolveMode(
        std::span<const PresentMode> supported) const noexcept = 0;

    // 0 means no explicit frame-rate cap.
    virtual uint32_t frameRateLimit() const noexcept = 0;
};

LOOM_API std::unique_ptr<PresentPolicy> createVSyncPresentPolicy();
LOOM_API std::unique_ptr<PresentPolicy> createMailboxPresentPolicy();
LOOM_API std::unique_ptr<PresentPolicy> createFixedRatePresentPolicy(
    uint32_t frames_per_second);
LOOM_API std::unique_ptr<PresentPolicy> createUnlimitedPresentPolicy();

}  // namespace loom
