#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace obng::bench::heap {
using H = std::uint32_t;
using Wide = std::uint64_t;
static_assert(std::atomic<Wide>::is_always_lock_free);

constexpr H Hash(H address) {
    auto h = address * 0x9E3779B9u;
    return h ^ (h >> 16);
}

constexpr bool Inside(H base, H size, H pointer) {
    return base != 0 && size <= UINT32_MAX - base && pointer >= base && pointer - base < size;
}

// The original allocator owns the lifetime. Before returning a new
// pointer, publish its request. Retire that request before entering Free.
// The consumer reads only a single atomic (site, requested size) per slot.
// It never reads a game pointer or follows the allocator's links.
template <std::size_t Capacity = 1u << 20, std::size_t Probes = 40>
class Live {
    static_assert(Capacity > 0 && !(Capacity & (Capacity - 1)) && Probes <= Capacity);
    std::atomic<H> key[Capacity]{};
    std::atomic<Wide> request[Capacity]{};

public:
    std::atomic<H> lost{}, unmatched{};

    void Acquire(H pointer, H caller, H bytes) {
        if (!pointer || !caller) return;
        const H index = Hash(pointer);
        for (std::size_t i = 0; i < Probes; ++i) {
            const auto slot = (index + i) & (Capacity - 1);
            H empty = 0;
            if (key[slot].load(std::memory_order_relaxed) == 0 &&
                key[slot].compare_exchange_strong(empty, pointer, std::memory_order_acquire)) {
                request[slot].store((Wide{caller} << 32) | bytes, std::memory_order_release);
                return;
            }
        }
        ++lost;
    }

    void Retire(H pointer) {
        if (!pointer) return;
        const H index = Hash(pointer);
        for (std::size_t i = 0; i < Probes; ++i) {
            const auto slot = (index + i) & (Capacity - 1);
            if (key[slot].load(std::memory_order_relaxed) == pointer) {
                request[slot].store(0, std::memory_order_relaxed);
                key[slot].store(0, std::memory_order_release);
                return;
            }
        }
        ++unmatched;
    }

    template <class Visitor>
    void Snapshot(Visitor visit) const {
        for (const auto& entry : request) {
            const auto value = entry.load(std::memory_order_acquire);
            if (value) visit(static_cast<H>(value >> 32), static_cast<H>(value));
        }
    }
};

struct Site {
    H caller{}, count{};
    Wide bytes{};
};

template <std::size_t Capacity = 32768>
struct Totals {
    static_assert(Capacity > 0 && !(Capacity & (Capacity - 1)));
    Site sites[Capacity]{};
    H lost{}, count{};
    Wide bytes{};

    void Add(H caller, H size) {
        ++count;
        bytes += size;
        auto at = Hash(caller);
        for (std::size_t i = 0; i < Capacity && i < 96; ++i) {
            auto& site = sites[(at + i) & (Capacity - 1)];
            if (!site.caller || site.caller == caller) {
                site.caller = caller;
                ++site.count;
                site.bytes += size;
                return;
            }
        }
        ++lost;
    }
};
}  // namespace obng::bench::heap
