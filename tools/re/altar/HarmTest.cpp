#include "Harm.h"
#include <cassert>
#include <initializer_list>
#include <limits>

using namespace altar::harm;

namespace {
const float nan = std::numeric_limits<float>::quiet_NaN();

void parts()
{
    assert(part(80, 80) == 1 && part(40, 80) == 0.5f);
    // Viblivion's own bar counts whole points and never leaves its frame.
    assert(part(79.9f, 80) == 79.0f / 80);
    assert(part(0.4f, 80) == 0 && part(-12, 80) == 0);
    assert(part(95, 80) == 1);
    for (const float full : { 0.0f, -1.0f, nan }) assert(part(80, full) == 0);
    assert(part(nan, 80) == 0);
}

void shares()
{
    assert(share(20, 60) == 0.25f && share(5, 0) == 1 && share(5, -3) == 1);
    assert(share(0, 80) == 0 && share(-1, 80) == 0 && share(nan, 80) == 0 && share(5, nan) == 1);
}

void counts()
{
    Wounds w;
    assert(w.state(1).hits == 0 && w.state(1).part == 1);
    w.took(80, 79.5f);
    auto h = w.state(0.9f);
    assert(h.hits == 1 && h.loss == 0.5f && h.part == 0.9f);
    // Nothing lost, healed or unreadable is no blow.
    w.took(79.5f, 79.5f);
    w.took(79.5f, 80);
    w.took(nan, 80);
    w.took(80, nan);
    assert(w.state(1).hits == 1);
    w.took(5, 0);
    h = w.state(0);
    assert(h.hits == 2 && h.loss == 5);
}

void refuses()
{
    assert(sound({ 0, 0, 0 }) && sound({ 1, 3, 2 }));
    for (const float bad : { -0.1f, 1.1f, nan }) assert(!sound({ bad, 0, 0 }));
    assert(!sound({ 1, 1, nan }) && !sound({ 1, 1, -1 }));
}

void flinches()
{
    Flinch f;
    // What happened before the pair followed is not shown late.
    assert(!f.observe({ 1, 4, 2 }, true));
    assert(!f.observe({ 1, 4, 2 }, true));
    assert(f.observe({ 0.9f, 5, 2 }, true));
    assert(!f.observe({ 0.9f, 5, 2 }, true));
    // Two between two frames are one reaction.
    assert(f.observe({ 0.8f, 7, 2 }, true));
    // Out of place: dropped, not kept for later.
    assert(!f.observe({ 0.7f, 8, 2 }, false));
    assert(!f.observe({ 0.7f, 8, 2 }, true));
    assert(!f.observe({ nan, 9, 2 }, true));
    assert(f.observe({ 0.6f, 9, 2 }, true));
    f.restart();
    assert(!f.observe({ 0.5f, 10, 2 }, true));
    assert(f.observe({ 0.5f, 11, 2 }, true));
}
}

int main()
{
    parts();
    shares();
    counts();
    refuses();
    flinches();
}
