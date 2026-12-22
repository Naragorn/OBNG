#pragma once
#include "Body.h"
#include <atomic>

// Whether one interior and the paired actors in it can carry on. No time limit makes it true.
namespace altar::ready
{
using Address = std::uintptr_t;

// Level objects by streaming event. GameThread writes, the sampler reads.
// A detached object stays refused until it is unloaded, even when a late load still shows it.
class Levels {
    enum State : unsigned { free, detached, shown };
    struct Slot {
        std::atomic<Address> object { 0 };
        std::atomic<unsigned> state { free };
    } slots[32];

    Slot* find(Address object)
    {
        for (auto& s : slots)
            if (s.object.load() == object)
                return &s;
        return nullptr;
    }
    void set(Address object, State state)
    {
        auto* s = object ? find(object) : nullptr;
        if (!s && object && (s = find(0)))
            s->object.store(object);
        if (s)
            s->state.store(state);
        else if (object)
            lost.store(true);
    }
    std::atomic<bool> lost { false }; // A full table can no longer prove anything.
public:
    void onShown(Address object)
    {
        auto* s = object ? find(object) : nullptr;
        if (!s || s->state.load() != detached)
            set(object, shown);
    }
    void onHidden(Address object)
    {
        auto* s = object ? find(object) : nullptr;
        if (s && s->state.load() == shown)
            s->state.store(free);
    }
    void onDetach(Address object) { set(object, detached); }
    void onUnloaded(Address object)
    {
        if (auto* s = object ? find(object) : nullptr) {
            s->state.store(free);
            s->object.store(0);
        }
    }
    bool isShown(Address object)
    {
        auto* s = object ? find(object) : nullptr;
        return s && !lost.load() && s->state.load() == shown;
    }
};

struct Place {
    Address cell = 0, entry = 0, level = 0;
    std::uint32_t id = 0;
    bool active = false;
    bool operator==(const Place&) const = default;
};

// The interior's own pairing entry at cell+0x58 leads to its level object.
template <class Fetch> Place locate(Address ref, const Fetch& fetch)
{
    Place p;
    Address back = 0;
    unsigned char kind = 0, state = 0;
    if (!body::get(fetch, ref, 0x80, p.cell) || !body::get(fetch, p.cell, 8, kind) || kind != 0x30
        || !body::get(fetch, p.cell, 0x10, p.id) || !body::get(fetch, p.cell, 0x58, p.entry)
        || !body::get(fetch, p.entry, 0, back) || back != p.cell || !body::get(fetch, p.entry, 8, p.level)
        || !body::get(fetch, p.entry, 0x10, state))
        return p;
    p.active = state == 1;
    return p;
}

// The presentation's level change state. Phase 1 fades out, 2 is black, 4 waits, 3 fades in.
// Its delayed callbacks act on whichever change is current when they fire, so a change that
// starts before the last one has ended loses its hold on the actors or its own load callback.
struct Travel {
    int phase = -1, waiting = -1;
    bool held = true;
    bool idle() const { return !phase && !waiting && !held; }
    bool dark() const { return phase == 1 || phase == 2; }
};

template <class Fetch> Travel travel(Address state, const Fetch& fetch)
{
    Travel t, now;
    unsigned char held = 1;
    if (!body::get(fetch, state, 0x78, now.phase) || !body::get(fetch, state, 0xc0, now.waiting)
        || !body::get(fetch, state, 0x200, held))
        return t;
    now.held = held;
    return now;
}

enum class Why : unsigned { ready, place, level, link, room, floor, pose, settling, travel };

class Gate {
    struct Identity {
        Address ref = 0, entry = 0, pawn = 0, movement = 0;
        bool operator==(const Identity&) const = default;
    } held[4];
    Place place;
    unsigned count = 0, size = 0;
    std::uint64_t last = 0;

    static Why check(const Place& p, bool shown, bool idle, const body::Body* list, unsigned n)
    {
        if (!p.id || !p.active || !p.level)
            return Why::place;
        if (!shown)
            return Why::level;
        if (!idle)
            return Why::travel;
        for (unsigned i = 0; i < n; ++i) {
            const auto& b = list[i];
            if (!b.active || !b.movement)
                return Why::link;
            if (b.cell != p.id)
                return Why::room;
            if (!body::supported(b))
                return Why::floor;
            if (!body::agrees(b))
                return Why::pose;
        }
        return Why::ready;
    }
public:
    static constexpr unsigned needed = 5; // Separate observations, about half a second here.
    static constexpr std::uint64_t maxGap = 1000; // An unobserved interval proves nothing.

    Why observe(
        std::uint64_t tick, const Place& p, bool shown, bool idle, const body::Body* list, unsigned n)
    {
        const auto why = n && n <= 4 ? check(p, shown, idle, list, n) : Why::link;
        if (why != Why::ready) {
            count = 0;
            return why;
        }
        bool same = count && p == place && n == size && tick > last && tick - last <= maxGap;
        for (unsigned i = 0; i < n; ++i) {
            const Identity now { list[i].ref, list[i].entry, list[i].pawn, list[i].movement };
            same = same && now == held[i];
            held[i] = now;
        }
        if (!same)
            count = 0;
        place = p;
        size = n;
        last = tick;
        if (count < needed)
            ++count;
        return count == needed ? Why::ready : Why::settling;
    }
};

// A binding starts only behind the gate. An attack may then move a pawn away from its held
// reference, so a pose or floor change alone does not end it. Anything structural does.
class Latch {
    bool open = false;
public:
    bool observe(Why why)
    {
        if (why == Why::ready)
            open = true;
        else if (why != Why::floor && why != Why::pose && why != Why::settling)
            open = false;
        return open;
    }
};
} // namespace altar::ready
