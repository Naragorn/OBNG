#include "Gait.h"
#include <cassert>
#include <cmath>
#include <initializer_list>
#include <limits>

using namespace altar::gait;
using altar::stream::Pace;

namespace {
void converts()
{
    // TES counts north up, UE counts it down, one unit is 1.42875 cm.
    const auto v = velocity({ 100, 0 });
    assert(std::fabs(v.x - 142.875) < 0.001 && v.y == 0 && v.z == 0);
    assert(std::fabs(velocity({ 0, 100 }).y + 142.875) < 0.001);
    // The pawn drops the move input when either axis is zero, the second one decides.
    for (const Pace p : { Pace { 100, 0 }, Pace { 0, 100 }, Pace { -100, 0 }, Pace { 0, -100 }, Pace { 70, -70 } }) {
        const auto r = request(p);
        assert(std::fabs(r.x) >= 1 && std::fabs(r.y) >= 1 && r.z == 0);
        assert(r.x * velocity(p).x >= 0 && r.y * velocity(p).y >= 0);
    }
}

void belongsToTheLedPawn()
{
    Stride stride;
    assert(!stride.leads(7) && !stride.moves(7, 0).valid);
    stride.lead(7, { 100, 50 }, 1000);
    assert(stride.leads(7) && !stride.leads(8) && !stride.leads(0));
    const auto got = stride.moves(7, 1010);
    assert(got.valid && got.pace.east == 100 && got.pace.north == 50);
    assert(!stride.moves(8, 1010).valid);
    // Led and standing: the pawn stays led, but nothing is written.
    stride.lead(7, {}, 1020);
    assert(stride.leads(7) && !stride.moves(7, 1020).valid);
    // Nothing new for a while means the presentation no longer knows.
    stride.lead(7, { 100, 50 }, 1030);
    assert(stride.moves(7, 1030 + memory).valid && !stride.moves(7, 1031 + memory).valid);
    assert(stride.leads(7));
    stride.release();
    assert(!stride.leads(7) && !stride.moves(7, 1031).valid);
    // Never a value that is no velocity.
    const float nan = std::numeric_limits<float>::quiet_NaN();
    stride.lead(7, { nan, 1 }, 2000);
    assert(!stride.moves(7, 2000).valid);
    stride.lead(7, { 1e9f, 1 }, 2000);
    assert(!stride.moves(7, 2000).valid);
}
}

int main()
{
    converts();
    belongsToTheLedPawn();
}
