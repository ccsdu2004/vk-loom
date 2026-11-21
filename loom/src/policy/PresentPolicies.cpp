#include <loom/policy/PresentPolicy.h>

#include <cstdio>
#include <memory>
#include <span>

namespace loom {
namespace {

const char* modeName(PresentMode mode) noexcept {
    switch (mode) {
        case PresentMode::Fifo:
            return "Fifo";
        case PresentMode::FifoRelaxed:
            return "FifoRelaxed";
        case PresentMode::Mailbox:
            return "Mailbox";
        case PresentMode::Immediate:
            return "Immediate";
    }
    return "Unknown";
}

class PresentPolicyBase final : public PresentPolicy {
public:
    PresentPolicyBase(const char* name, PresentMode preferred,
                      uint32_t frame_rate_limit) noexcept
        : name_(name),
          preferred_(preferred),
          frame_rate_limit_(frame_rate_limit) {}

    const char* name() const noexcept override;
    PresentMode preferredMode() const noexcept override;
    PresentMode resolveMode(
        std::span<const PresentMode> supported) const noexcept override;
    uint32_t frameRateLimit() const noexcept override;

private:
    const char* name_;
    PresentMode preferred_;
    uint32_t    frame_rate_limit_;
};

const char* PresentPolicyBase::name() const noexcept {
    return name_;
}

PresentMode PresentPolicyBase::preferredMode() const noexcept {
    return preferred_;
}

PresentMode PresentPolicyBase::resolveMode(
    std::span<const PresentMode> supported) const noexcept {
    for (PresentMode mode : supported) {
        if (mode == preferred_) {
            return preferred_;
        }
    }

    if (preferred_ != PresentMode::Fifo) {
        std::fprintf(stderr,
                     "loom: %s: preferred present mode %s is unsupported; "
                     "falling back to Fifo\n",
                     name_, modeName(preferred_));
    }
    return PresentMode::Fifo;
}

uint32_t PresentPolicyBase::frameRateLimit() const noexcept {
    return frame_rate_limit_;
}

}  // namespace

std::unique_ptr<PresentPolicy> createVSyncPresentPolicy() {
    return std::make_unique<PresentPolicyBase>("VSyncPresentPolicy",
                                               PresentMode::Fifo, 0);
}

std::unique_ptr<PresentPolicy> createMailboxPresentPolicy() {
    return std::make_unique<PresentPolicyBase>("MailboxPresentPolicy",
                                               PresentMode::Mailbox, 0);
}

std::unique_ptr<PresentPolicy> createFixedRatePresentPolicy(
    uint32_t frames_per_second) {
    return std::make_unique<PresentPolicyBase>("FixedRatePresentPolicy",
                                               PresentMode::Fifo,
                                               frames_per_second);
}

std::unique_ptr<PresentPolicy> createUnlimitedPresentPolicy() {
    return std::make_unique<PresentPolicyBase>("UnlimitedPresentPolicy",
                                               PresentMode::Immediate, 0);
}

}  // namespace loom
