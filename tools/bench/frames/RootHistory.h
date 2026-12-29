#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace obng::bench::roots {
using Id = std::uint32_t;
using Tick = std::uint64_t;
struct Record {
    Id form;
    Tick created, drop, freed;
    std::int32_t remaining;
};

template <std::size_t Max = 4096, std::size_t Groups = 16384, std::size_t Ways = 4>
class History {
    static_assert(Groups && (Groups & (Groups - 1)) == 0 && Max && Ways);
    struct Entry {
        Id key{}, form{};
        Tick created{};
        std::atomic<bool> ready{};
        std::atomic<Tick> drop{}, freed{};
        std::atomic<std::int32_t> remaining{};
    };
    struct Group { std::atomic<Id> slot[Ways]{}; };
    Group map[Groups]{};
    Entry entries[Max]{};
    std::atomic<Id> count{};

    Group& Select(Id address) {
        const auto h = address * 0x9E3779B9u;
        return map[(h ^ (h >> 16)) & (Groups - 1)];
    }

public:
    std::atomic<Id> lost{}, conflicts{}, duplicateDrops{};

    // Concurrent operations on distinct models. One lifetime per address,
    // serialized by the engine's own reference and allocator ownership.
    Id Remember(Id address, Id form, Tick created) {
        if (!address || !form) return 0;
        auto& group = Select(address);
        for (auto& slot : group.slot) {
            const Id n = slot.load(std::memory_order_acquire);
            if (n && entries[n - 1].key == address) {
                if (entries[n - 1].form != form) ++conflicts;
                return n;
            }
        }
        const Id i = count.fetch_add(1, std::memory_order_relaxed);
        if (i < Max) {
            Entry& v = entries[i];
            v.key = address;
            v.form = form;
            v.created = created;
            for (auto& slot : group.slot) {
                Id empty = 0;
                if (slot.compare_exchange_strong(empty, i + 1, std::memory_order_release)) {
                    v.ready.store(true, std::memory_order_release);
                    return i + 1;
                }
            }
        }
        ++lost;
        return 0;
    }

    void Drop(Id token, std::int32_t remaining, Tick tick) {
        if (!token || token > Max) return;
        Entry& v = entries[token - 1];
        if (v.drop.load()) {
            ++duplicateDrops;
            return;
        }
        v.remaining.store(remaining, std::memory_order_relaxed);
        v.drop.store(tick, std::memory_order_release);
    }

    template <class Clock>
    void Free(Id address, Clock clock) {
        if (!address) return;
        for (auto& slot : Select(address).slot) {
            Id n = slot.load(std::memory_order_acquire);
            if (n && entries[n - 1].key == address && slot.compare_exchange_strong(n, 0)) {
                entries[n - 1].freed.store(clock(), std::memory_order_release);
                return;
            }
        }
    }

    template <class Visitor>
    void Snapshot(Visitor visit) const {
        const auto end = count.load();
        for (Id i = 0; i < Max && i < end; ++i) {
            const auto& v = entries[i];
            if (!v.ready.load(std::memory_order_acquire)) continue;
            const auto freed = v.freed.load(std::memory_order_acquire);
            const auto drop = v.drop.load(std::memory_order_acquire);
            visit(i + 1, Record{v.form, v.created, drop, freed, drop ? v.remaining.load() : 0});
        }
    }
};
}  // namespace obng::bench::roots
