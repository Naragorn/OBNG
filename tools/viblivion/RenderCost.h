#pragma once

// Private x86/x64 builds only. Attribute time to the innermost active route.
// ABBA alternates full attribution with a scene-only reference in the same fight.
namespace render_cost
{
using Tick = unsigned long long;
enum Stage : unsigned { Scene, Driver, Walk, Finish, Alpha, List, Record, Shape, Plain, Skin, Count };
constexpr unsigned Block = 16;

struct Group {
    Tick ticks[Count] { };
    unsigned calls[Count] { };
    unsigned frames { }, visits { };

    Tick total() const
    {
        Tick sum = 0;
        for (auto v : ticks)
            sum += v;
        return sum;
    }
};

struct Book {
    Group rows[2] { };
    Tick since { }, cycles { }, last { };
    unsigned depth { }, frames { }, errors { }, mode { };
    Stage stage = Scene;

    bool active() const
    {
        return depth != 0;
    }
    bool detailed() const
    {
        return active() && mode != 0;
    }

    void reset(Tick now, Tick tick)
    {
        *this = { };
        since = now;
        cycles = tick;
        mode = 1;
    }

    bool start(Tick now, Tick tick)
    {
        if (!since) {
            reset(now, tick);
            return false;
        }
        if (depth || now <= since || tick <= cycles) {
            ++errors;
            depth = 0;
        }
        ++rows[mode].frames;
        ++frames;
        mode = (frames % 4 == 0 || frames % 4 == 3);
        return frames == Block;
    }

    void charge(Tick tick)
    {
        if (tick >= last)
            rows[mode].ticks[stage] += tick - last;
        else
            ++errors;
        last = tick;
    }

    Stage enter(Stage next, Tick tick)
    {
        charge(tick);
        ++rows[mode].calls[next];
        const Stage old = stage;
        stage = next;
        return old;
    }

    void leave(Stage previous, Tick tick)
    {
        charge(tick);
        stage = previous;
    }

    void enterScene(unsigned level, Tick tick)
    {
        if (active() || !since)
            return;
        depth = level;
        last = tick;
        stage = Scene;
        ++rows[mode].calls[Scene];
    }

    void exitScene(unsigned level, Tick tick)
    {
        if (level && level == depth) {
            charge(tick);
            if (stage != Scene)
                ++errors;
            depth = 0;
        }
    }
};

inline thread_local Book book { };
inline Tick stamp()
{
    return __builtin_ia32_rdtsc();
}

struct Scope {
    Stage previous = Count;

    explicit Scope(Stage stage)
    {
        if (book.detailed())
            previous = book.enter(stage, stamp());
    }
    ~Scope()
    {
        if (previous != Count)
            book.leave(previous, stamp());
    }
};

struct Visit {
    bool outer = false;
    Visit()
    {
        if (!book.detailed())
            return;
        ++book.rows[1].visits;
        if (book.stage == Driver) {
            outer = true;
            book.enter(Walk, stamp());
        }
    }
    ~Visit()
    {
        if (outer)
            book.leave(Driver, stamp());
    }
};

struct Root {
    bool outer;
    Root()
        : outer(!book.active())
    {
        if (outer)
            book.enterScene(1, stamp());
    }
    ~Root()
    {
        if (outer)
            book.exitScene(1, stamp());
    }
};

// The caller supplies monotonic nanoseconds and the diagnostic log sink.
template <class Sink> void step(Tick now, Sink sink)
{
    const Tick tick = stamp();
    if (!book.start(now, tick))
        return;
    for (unsigned m = 0; m < 2; ++m) {
        const auto& g = book.rows[m];
        sink("RenderCost %llu %llu %llu %u %u %u %u %llu/%u %llu/%u %llu/%u %llu/%u %llu/%u "
             "%llu/%u %llu/%u %llu/%u %llu/%u %llu/%u",
            book.since, now, tick - book.cycles, book.errors, m, g.frames, g.visits, g.ticks[Scene],
            g.calls[Scene], g.ticks[Driver], g.calls[Driver], g.ticks[Walk], g.calls[Walk], g.ticks[Finish],
            g.calls[Finish], g.ticks[Alpha], g.calls[Alpha], g.ticks[List], g.calls[List], g.ticks[Record],
            g.calls[Record], g.ticks[Shape], g.calls[Shape], g.ticks[Plain], g.calls[Plain], g.ticks[Skin],
            g.calls[Skin]);
    }
    book.reset(now, tick);
}
} // namespace render_cost
