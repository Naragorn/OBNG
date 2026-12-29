#pragma once

#include <atomic>
#include <cstdint>

#include "PublishedWords.h"

namespace obng::engine::diagnostics::hang_watch {

struct StepStamp {
    std::uint64_t number;
    std::int64_t tick;
};
static_assert(sizeof(StepStamp) == 16);

// The millisecond observer may miss several whole steps. Only the very
// next start gives the duration of a particular sampled step.
constexpr bool HasEnd(StepStamp sampled, StepStamp next) {
    return sampled.number != 0 && next.number > sampled.number &&
           next.number - sampled.number == 1 && next.tick >= sampled.tick;
}

// The main loop is the only writer. The hang check needs just the count.
// Only the optional hitch sampler consumes the clock and the paired stamp.
class StepProgress {
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);

public:
    template<bool Timed, class Clock>
    void Begin(Clock clock) {
        const auto step = ++sequence_;
        if constexpr (Timed) {
            const StepStamp stamp{step, clock()};
            timed_.Publish(stamp);
        }
        count_.store(step, std::memory_order_relaxed);
    }

    std::uint64_t Count() const { return count_.load(std::memory_order_relaxed); }

    bool Read(StepStamp& out) const {
        StepStamp stamp;
        if (!timed_.Read(stamp) || stamp.number != Count()) return false;
        out = stamp;
        return true;
    }

private:
    std::uint64_t sequence_ = 0;
    std::atomic<std::uint64_t> count_{0};
    PublishedWords<StepStamp> timed_;
};

}  // namespace obng::engine::diagnostics::hang_watch
