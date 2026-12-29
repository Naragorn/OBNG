#pragma once

#include <cstdint>

namespace obng::bench::arena {
using Id = std::uint32_t;
constexpr Id kCount = 50;
constexpr Id kLimit = 2048;

// One test event only. Allow the ten console placements to finish on
// different ticks. Do not retry if combat ends or the roster is wrong.
struct Trigger {
    bool armed{}, fired{};
    Id start{};

    bool Due(Id targeting, Id now) {
        if (fired) return false;
        if (!armed && targeting) {
            start = now;
            armed = true;
        }
        if (!armed || now - start < 2000) return false;
        fired = true;
        return targeting != 0;
    }
};

enum class Status { Outside, TooMany, Duplicate, Invalid, Incomplete, Changed, Sent };
struct Report {
    Status status{};
    Id visited{}, found{}, sent{}, acknowledged{};
};

template <Id Count>
struct Roster {
    static_assert(Count == kCount || Count == 64);
    Id ids[Count]{};

    template <class Port>
    bool Gather(Port& p, Id cell, Report& r) {
        Id node = p.Head(cell);
        for (; node && r.visited < kLimit; node = p.Next(node)) {
            ++r.visited;
            const Id id = p.Bandit(p.Entry(node), cell);
            if (!id) continue;
            if (r.found == Count) {
                r.status = Status::TooMany;
                return false;
            }
            // Sorted IDs make issue order independent of the cell list.
            Id pos = r.found;
            while (pos && id < ids[pos - 1]) {
                ids[pos] = ids[pos - 1];
                --pos;
            }
            if (pos && id == ids[pos - 1]) {
                r.status = Status::Duplicate;
                return false;
            }
            ids[pos] = id;
            ++r.found;
        }
        if (node || r.found != Count) {
            r.status = node ? Status::Invalid : Status::Incomplete;
            return false;
        }
        return true;
    }
};

template <Id Count = kCount, class Port>
Report Start(Port& p) {
    Report r;
    const Id cell = p.Arena();
    if (!cell) return r;
    Roster<Count> roster;
    p.Lock(cell);
    const bool ready = roster.Gather(p, cell, r);
    p.Unlock(cell);
    if (!ready) return r;
    r.status = Status::Changed;
    for (auto id : roster.ids) {
        if (p.Bandit(p.Lookup(id), cell) != id) return r;
    }
    for (auto id : roster.ids) {
        const auto ref = p.Lookup(id);
        if (p.Arena() != cell || p.Bandit(ref, cell) != id) return r;
        ++r.sent;
        if (p.Command(ref)) ++r.acknowledged;
    }
    r.status = Status::Sent;
    return r;
}
}  // namespace obng::bench::arena
