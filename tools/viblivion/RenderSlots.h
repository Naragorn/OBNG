#pragma once

#include "RenderCost.h"

namespace render_cost
{
struct SlotSum {
    Tick ticks { };
    unsigned calls { };
};
inline thread_local SlotSum slots[2][8] { };
inline thread_local bool insideSlot { };

struct SlotTime {
    SlotSum* sum { };
    Tick start { };

    explicit SlotTime(unsigned slot)
    {
        if (slot < 10 || slot > 17 || insideSlot || !book.detailed())
            return;
        if (book.stage != Plain && book.stage != Skin)
            return;
        sum = &slots[book.stage == Skin][slot - 10];
        insideSlot = true;
        start = stamp();
    }

    ~SlotTime()
    {
        if (!sum)
            return;
        const Tick end = stamp();
        if (end < start)
            ++book.errors;
        else
            sum->ticks += end - start;
        ++sum->calls;
        insideSlot = false;
    }
};

template <class Call> decltype(auto) timed(unsigned slot, Call call)
{
    SlotTime watch(slot);
    return call();
}

template <class Sink> void flushSlots(Sink sink)
{
    if (book.frames + 1 != Block)
        return;
    for (unsigned kind = 0; kind < 2; ++kind) {
        auto& g = slots[kind];
        sink("RenderSlots %llu %u %llu/%u %llu/%u %llu/%u %llu/%u %llu/%u %llu/%u %llu/%u %llu/%u",
            book.since, kind, g[0].ticks, g[0].calls, g[1].ticks, g[1].calls, g[2].ticks, g[2].calls,
            g[3].ticks, g[3].calls, g[4].ticks, g[4].calls, g[5].ticks, g[5].calls, g[6].ticks, g[6].calls,
            g[7].ticks, g[7].calls);
        for (auto& row : g)
            row = { };
    }
}
} // namespace render_cost
