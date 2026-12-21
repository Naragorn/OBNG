#pragma once

// Native only. Attribute the original profiler's deltas, with no extra clock reads.
#include "RenderSlots.h"
#include <cstdint>
#include <cstdio>

namespace render_cost
{
struct Counters {
    Tick ticks { };
    unsigned calls { }, skipped { };
};
inline thread_local Counters states[10] { };
inline thread_local unsigned stateErrors { };

template <unsigned Index> struct State {
    const std::int64_t& ticks;
    const unsigned& skipped;
    const unsigned& calls;
    const std::int64_t start;
    const unsigned before, first;
    const bool active;

    State(const std::int64_t& t, const unsigned& s, const unsigned& c)
        : ticks(t)
        , skipped(s)
        , calls(c)
        , start(t)
        , before(s)
        , first(c)
        , active(book.detailed())
    {
    }

    ~State()
    {
        if (!active)
            return;
        // A nested call, reset or disabled clock invalidates this attribution.
        if (ticks < start || skipped - before > 1 || calls - first != 1) {
            ++stateErrors;
            return;
        }
        auto& row = states[Index];
        row.ticks += ticks - start;
        row.skipped += skipped - before;
        ++row.calls;
    }
};

inline void flushStates()
{
    if (book.frames + 1 != Block)
        return;
    std::fprintf(stderr, "RenderStates %llu %u", book.since, stateErrors);
    for (auto& row : states) {
        std::fprintf(stderr, " %llu/%u/%u", row.ticks, row.calls, row.skipped);
        row = { };
    }
    std::fputc('\n', stderr);
    stateErrors = 0;
}
} // namespace render_cost
