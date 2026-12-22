#include "Guard.h"
#include <cassert>
#include <limits>

using namespace altar::guard;

namespace {
const float nan = std::numeric_limits<float>::quiet_NaN();
Guard frame(Word up, Word mine = 0, Word his = 0) { return { up, { mine, 0.3f, 2, 1 }, { his, 0.5f, 0, 0 } }; }

void counts()
{
    Parries p;
    assert(p.state().hits == 0);
    p.took(0.4f, 80, 78, true);
    assert(p.state().hits == 1 && p.state().part == 0.4f && p.state().loss == 2 && p.state().recoil == 1);
    p.took(0, 78, 78, false); // Nothing lost, and the loss of the blow before is not kept.
    assert(p.state().hits == 2 && p.state().part == 0 && p.state().loss == 0 && p.state().recoil == 0);
    assert(raised(true, false) == 1 && raised(false, true) == 2 && raised(true, true) == 3 && raised(false, false) == 0);
}

void stances()
{
    Shield s;
    auto o = s.observe(frame(1), true);
    // The first frame sets both, whatever the pair did before it was bound.
    assert(o.player.turn && o.player.up && o.target.turn && !o.target.up);
    o = s.observe(frame(1), true);
    assert(!o.player.turn && !o.target.turn);
    // A stance is no movement, it follows also while the pair is on its way.
    o = s.observe(frame(2), false);
    assert(o.player.turn && !o.player.up && o.target.turn && o.target.up);
    assert(s.up() == 2);
    s.restart();
    assert(s.up() == 0);
}

void parries()
{
    Shield s;
    auto o = s.observe(frame(1, 4, 7), true);
    assert(!o.player.parry && !o.target.parry); // From before the pair was bound.
    o = s.observe(frame(1, 5, 7), true);
    assert(o.player.parry && !o.target.parry);
    o = s.observe(frame(1, 5, 7), true);
    assert(!o.player.parry && !o.target.parry);
    o = s.observe(frame(1, 5, 8), true);
    assert(!o.player.parry && o.target.parry);
    // Away from their places it is dropped and not shown later.
    o = s.observe(frame(1, 6, 9), false);
    assert(!o.player.parry && !o.target.parry);
    o = s.observe(frame(1, 6, 9), true);
    assert(!o.player.parry && !o.target.parry);
}

void refuses()
{
    assert(sound(frame(3)));
    for (const float bad : { -0.1f, 1.1f, nan }) {
        auto f = frame(0, 1);
        f.player.part = bad;
        assert(!sound(f));
        assert(bad == 1.1f || !sound(Parry { 1, 0, bad, 0 }));
        Shield s;
        const auto o = s.observe(f, true);
        assert(!o.player.turn && !o.target.turn && !o.player.parry);
    }
    assert(!sound(frame(4)));
}
}

int main()
{
    counts();
    stances();
    parries();
    refuses();
}
