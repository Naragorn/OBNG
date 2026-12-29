#include "Check.h"
#include "engine/diagnostics/StepProgress.h"

#include <atomic>
#include <cstdint>
#include <thread>

namespace {
namespace hw = obng::engine::diagnostics::hang_watch;

// Cross both 32-bit words. The reader can check both against the step.
constexpr std::int64_t Tick(std::uint64_t step) {
    return static_cast<std::int64_t>(step * 0x100000011ULL + 0xFFFFFFFEu);
}

bool Modes() {
    hw::StepProgress plain, timed;
    hw::StepStamp stamp{81, -2};
    if (plain.Count() || timed.Count() || timed.Read(stamp)) return false;
    unsigned reads = 0;
    for (unsigned i = 1; i <= 100000; ++i) {
        const auto clock = [&] { return Tick(++reads); };
        plain.Begin<false>(clock);
        if (plain.Count() != i || reads != i-1 || plain.Read(stamp)) return false;
        timed.Begin<true>(clock);
        if (timed.Count() != i || reads != i || !timed.Read(stamp)) return false;
        if (stamp.number != i || stamp.tick != Tick(i)) return false;
    }
    timed.Begin<false>([] { return Tick(0); });
    return !timed.Read(stamp) && stamp.number == 100000 && stamp.tick == Tick(100000);
}

bool Overlap() {
    hw::StepProgress progress;
    std::atomic<bool> ready{}, done{};
    bool good = true;
    progress.Begin<true>([] { return Tick(1); });
    std::thread observer([&] {
        hw::StepStamp stamp{};
        if (!progress.Read(stamp) || stamp.number != 1 || stamp.tick != Tick(1)) good = false;
        ready.store(true);
        do {
            const hw::StepStamp last = stamp;
            if (progress.Read(stamp)) {
                if (stamp.number < last.number || stamp.tick != Tick(stamp.number)) good = false;
            } else if (stamp.number != last.number || stamp.tick != last.tick) good = false;
        } while (!done.load());
    });
    while (!ready.load()) std::this_thread::yield();
    for (unsigned i = 2; i <= 100000; ++i) progress.Begin<true>([i] { return Tick(i); });
    done.store(true);
    observer.join();
    hw::StepStamp last{};
    return good && progress.Read(last) && last.number == 100000 && last.tick == Tick(100000);
}
}  // namespace

int main() {
    Section("Main-loop watch publication");
    Check(Modes(), "no clock on count-only steps, exact timestamps and no stale sample");
    Check(Overlap(), "a reader racing 100,000 timed steps never mixes the count and tick");
    Check(hw::HasEnd({1, 200}, {2, 200}) && hw::HasEnd({2, 200}, {3, 300}), "adjacent steps");
    Check(!hw::HasEnd({0, 0}, {1, 100}) && !hw::HasEnd({1, 50}, {3, 300}), "no start or skipped end");
    Check(!hw::HasEnd({2, 10}, {2, 10}) && !hw::HasEnd({3, 20}, {2, 30}), "same or earlier step");
    Check(!hw::HasEnd({1, 500}, {2, 0}) && !hw::HasEnd({UINT64_MAX, 0}, {0, 1}), "counter reversal or wrap");
    return Failures();
}
