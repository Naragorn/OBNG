#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace obng::bench::owners {
using Id = std::uint32_t;
using Tick = std::uint64_t;
struct Event {
    Tick tick;
    Id caller;
    Id thread;
    std::int32_t delta;
    std::int32_t count;
};

// Lock on to the first model of the selected reference. After a free
// never follow the address again, even if the allocator recycles it.
struct Target {
    static constexpr Id closed = 0xFFFFFFFFu;
    std::atomic<Id> address{};

    bool Start(Id field) {
        Id empty = 0;
        return field && field != closed && address.compare_exchange_strong(empty, field);
    }

    bool Matches(Id field) const {
        return field && field != closed && address.load(std::memory_order_relaxed) == field;
    }

    void Retire(Id field) {
        if (Matches(field)) address.compare_exchange_strong(field, closed);
    }
};

// Bounded append-only log. One timer drains the published prefix.
// Never skip an earlier producer that has reserved but not filled a slot.
template <Id Capacity = 262144>
class Trace {
    static_assert(Capacity > 0);
    struct Slot { Event event{}; std::atomic<bool> ready{}; };
    Slot slots[Capacity]{};
    std::atomic<Id> reserved{};
    Id drained{};

public:
    Id Reserve() {
        const auto i = reserved.fetch_add(1, std::memory_order_relaxed);
        return i < Capacity ? i + 1 : 0;
    }

    void Publish(Id token, Event value) {
        if (token && token <= Capacity) {
            Slot& slot = slots[token - 1];
            slot.event = value;
            slot.ready.store(true, std::memory_order_release);
        }
    }

    Id Total() const { return reserved.load(std::memory_order_relaxed); }

    template <class Visit>
    Id Drain(Visit visit) {
        const Id end = Total();
        while (drained < Capacity && drained < end && slots[drained].ready.load(std::memory_order_acquire)) {
            visit(drained + 1, slots[drained].event);
            ++drained;
        }
        return drained;
    }
};
}  // namespace obng::bench::owners
