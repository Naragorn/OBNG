#include "Ready.h"
#include <cassert>
#include <map>

using namespace altar;
using ready::Gate;
using ready::Levels;
using ready::Place;
using ready::Why;

namespace {
const Place room { 0x100, 0x200, 0x300, 0x260df, true };

body::Body standing(unsigned id)
{
    body::Body b;
    b.ref = id;
    b.entry = id + 1;
    b.pawn = id + 2;
    b.movement = id + 3;
    b.base = 0x900;
    b.cell = room.id;
    b.mode = body::walking;
    b.floor = 3;
    b.distance = 2.15f;
    b.at[0] = 10;
    b.root[0] = 10 * body::unitScale;
    b.root[2] = 90;
    b.active = true;
    return b;
}

struct Scene {
    Gate gate;
    body::Body list[2] { standing(0x1000), standing(0x2000) };
    Place place = room;
    bool shown = true, idle = true;
    std::uint64_t tick = 100;
    Why step(unsigned by = 100) { return gate.observe(tick += by, place, shown, idle, list, 2); }
    void settle()
    {
        for (unsigned i = 1; i < Gate::needed; ++i)
            assert(step() == Why::settling);
        assert(step() == Why::ready);
    }
};

template <class Change> void breaks(Why expected, Change change)
{
    Scene s;
    s.settle();
    const auto before = s;
    change(s);
    assert(s.step() == expected);
    s.list[0] = before.list[0];
    s.list[1] = before.list[1];
    s.place = before.place;
    s.shown = s.idle = true;
    s.settle(); // Starts over, does not resume.
}

void gate()
{
    Scene s;
    s.settle();
    assert(s.step() == Why::ready);
    breaks(Why::level, [](Scene& s) { s.shown = false; });
    breaks(Why::travel, [](Scene& s) { s.idle = false; });
    breaks(Why::place, [](Scene& s) { s.place.level = 0; });
    breaks(Why::place, [](Scene& s) { s.place.active = false; });
    breaks(Why::room, [](Scene& s) { s.list[1].cell = 0x1fbb9; });
    breaks(Why::floor, [](Scene& s) { s.list[1].mode = body::falling; });
    breaks(Why::floor, [](Scene& s) { s.list[0].base = 0; });
    breaks(Why::pose, [](Scene& s) { s.list[1].root[2] = -2700; });
    breaks(Why::link, [](Scene& s) { s.list[0].active = false; });
    // A new pawn or a gap restarts the count although every single sample is good.
    Scene n;
    n.settle();
    n.list[1].pawn += 8;
    n.settle();
    assert(n.step(5000) == Why::settling);
    assert(n.step(0) == Why::settling); // The same tick is not another observation.
    for (unsigned i = 2; i < Gate::needed; ++i)
        assert(n.step() == Why::settling);
    assert(n.step() == Why::ready);
    assert(n.gate.observe(9000, room, true, true, n.list, 0) == Why::link);
}

// Trial 1. The dungeon loads after the request to leave it, is detached, then still shown.
void lateLoad()
{
    Levels levels;
    levels.onShown(0xa0);
    assert(levels.isShown(0xa0) && !levels.isShown(0xb0) && !levels.isShown(0));
    levels.onDetach(0xa0);
    levels.onHidden(0xa0);
    assert(!levels.isShown(0xa0));
    levels.onUnloaded(0xa0);
    levels.onDetach(0xb0);
    levels.onShown(0xb0);
    assert(!levels.isShown(0xb0));
    levels.onUnloaded(0xb0);
    levels.onShown(0xb0); // A later object at the same address.
    assert(levels.isShown(0xb0));
    levels.onHidden(0xb0);
    assert(!levels.isShown(0xb0));
    levels.onShown(0xb0);
    assert(levels.isShown(0xb0));
    for (unsigned i = 0; i < 40; ++i)
        levels.onDetach(0x1000 + i);
    assert(!levels.isShown(0xb0));
}

// Trial 5. A shown level and a floor do not end the change.
void phases()
{
    std::map<std::uintptr_t, unsigned> words { { 0x1078, 0 }, { 0x10c0, 0 }, { 0x1200, 0 } };
    const auto fetch = [&](std::uintptr_t at, void* out, std::size_t n) {
        if (!words.count(at))
            return false;
        __builtin_memcpy(out, &words[at], n);
        return true;
    };
    const auto now = [&] { return ready::travel(0x1000, fetch); };
    assert(now().idle() && !now().dark());
    for (unsigned phase : { 1, 2, 3, 4 }) {
        words[0x1078] = phase;
        assert(!now().idle() && now().dark() == (phase < 3));
    }
    words[0x1078] = 0;
    words[0x10c0] = 1;
    assert(!now().idle());
    words[0x10c0] = 0;
    words[0x1200] = 1;
    assert(!now().idle());
    words.erase(0x1200);
    assert(!now().idle() && !now().dark()); // Unknown is neither.
    assert(!ready::travel(0, fetch).idle());
}

void latch()
{
    ready::Latch l;
    assert(!l.observe(Why::settling) && !l.observe(Why::pose) && l.observe(Why::ready));
    assert(l.observe(Why::pose) && l.observe(Why::floor) && l.observe(Why::settling));
    for (auto why : { Why::place, Why::level, Why::travel, Why::link, Why::room }) {
        assert(!l.observe(why) && !l.observe(Why::settling));
        assert(l.observe(Why::ready));
    }
}

void locate()
{
    std::map<std::uintptr_t, std::uint64_t> words { { 0x1080, 0x2000 }, { 0x2058, 0x3000 }, { 0x3000, 0x2000 },
        { 0x3008, 0x4000 } };
    const auto fetch = [&](std::uintptr_t at, void* out, std::size_t n) {
        std::uint64_t v = at == 0x2008 ? 0x30 : at == 0x2010 ? 0x260df : at == 0x3010 ? 1 : 0;
        if (!v) {
            if (!words.count(at))
                return false;
            v = words[at];
        }
        __builtin_memcpy(out, &v, n);
        return true;
    };
    const auto p = ready::locate(0x1000, fetch);
    assert(p.id == 0x260df && p.level == 0x4000 && p.active);
    words[0x3000] = 0x2008;
    assert(!ready::locate(0x1000, fetch).active);
    words.erase(0x3000);
    assert(!ready::locate(0x1000, fetch).active);
}
} // namespace

int main()
{
    gate();
    lateLoad();
    phases();
    latch();
    locate();
}
