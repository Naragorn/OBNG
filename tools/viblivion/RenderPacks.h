#pragma once

#include "RenderSlots.h"

namespace render_cost
{
// Count observed A -> B -> A declaration transitions only. Neither buffer contents
// nor identity beyond the observed sequence are inferred from the handles.
struct History {
    unsigned record { }, data { }, from { }, to { };
    bool note(unsigned key, unsigned source, unsigned previous, unsigned next, bool changed)
    {
        if (!changed || !previous || !next || !key || !source || previous == next) {
            *this = { };
            return false;
        }
        const bool repeat = record == key && data == source && previous == to && next == from;
        *this = { key, source, previous, next };
        return repeat;
    }
};

inline thread_local History transitions[2048] { };
inline thread_local SlotSum packCosts[4] { };

struct PackTime {
    Tick start = book.detailed() ? stamp() : 0;
    unsigned bucket = 3;

    void decision(
        unsigned record, unsigned data, unsigned oldLayout, unsigned layout, bool changed, bool skipped)
    {
        if (!book.active())
            return;
        auto& history = transitions[((record >> 4) ^ (record >> 15)) & 2047];
        const bool repeat = history.note(record, data, oldLayout, layout, changed);
        bucket = changed ? (repeat ? 0 : 1) : (skipped ? 2 : 3);
    }

    ~PackTime()
    {
        if (!start)
            return;
        const Tick end = stamp();
        if (end < start)
            ++book.errors;
        else
            packCosts[bucket].ticks += end - start;
        ++packCosts[bucket].calls;
    }
};

template <class Sink> void flushPacks(Sink sink)
{
    if (book.frames + 1 != Block)
        return;
    auto& p = packCosts;
    sink("RenderPacks %llu %llu/%u %llu/%u %llu/%u %llu/%u", book.since, p[0].ticks, p[0].calls, p[1].ticks,
        p[1].calls, p[2].ticks, p[2].calls, p[3].ticks, p[3].calls);
    for (auto& row : p)
        row = { };
}
} // namespace render_cost
