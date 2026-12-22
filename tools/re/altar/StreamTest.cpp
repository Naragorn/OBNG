#include "Stream.h"
#include <cassert>
#include <initializer_list>
#include <limits>

using namespace altar::stream;

namespace {
const World room { 52, altar::loop::roomId, 3, altar::loop::playerId, 2, altar::loop::npcId, 4 };
const Pose me { 80, 322, 613, -154 }, him { 16, 348, 510, -154 };

void wholeOrNothing()
{
    assert(!whole(Frame {}));
    const Frame good = seal({ room, 10, { me, 5.9f }, { him, 0 }, {}, {}, {}, 0 });
    assert(whole(good));
    // A reader can meet a half-written frame. Any single changed word must show.
    for (unsigned i = 0; i < sizeof(Frame); i += 4) {
        Frame torn = good;
        reinterpret_cast<unsigned char*>(&torn)[i] ^= 1;
        assert(!whole(torn));
    }
    assert(!whole(seal({ room, 0, { me, 0 }, { him, 0 }, {}, {}, {}, 0 })));
    // No world is a valid statement: the authority has no pair right now.
    assert(whole(seal({ {}, 11, {}, {}, {}, {}, {}, 0 })));
}

void turns()
{
    const float full = 6.2831853f;
    assert(turn(0.1f, full - 0.1f) < 0.201f && turn(full - 0.1f, 0.1f) < 0.201f);
    assert(turn(-1, full - 1) < 0.001f);
    assert(turn(0, 3.1415927f) > 3.14f);
    assert(!(turn(0, std::numeric_limits<float>::quiet_NaN()) <= 4));
}

void remembers()
{
    History past;
    assert(!past.saw(10, me, him));
    // The target walks four units per update, faster than the tolerance allows for a late report.
    auto at = [](Word tick) { auto p = him; p.y -= 4.0f * static_cast<float>(tick); return p; };
    for (Word i = 1; i <= 40; ++i)
        past.add(i, me, at(i));
    assert(past.saw(40, me, at(40)));
    assert(past.saw(40, me, at(40 - History::reach)));
    assert(!past.saw(40, me, at(40 - History::reach - 3)));
    // Both must have stood there at the same moment.
    auto aside = me;
    aside.x += 40;
    past.add(41, aside, at(41));
    assert(!past.saw(41, aside, at(30)));
    assert(past.saw(41, aside, at(41)));
    // An old entry does not come back when nothing new was added.
    assert(!past.saw(41 + History::reach + 1, aside, at(41)));
    past.clear();
    assert(!past.saw(41, aside, at(41)));
    // A dead or missing actor never matches.
    past.add(42, me, {});
    assert(!past.saw(42, me, {}));
}

void paces()
{
    History past;
    assert(past.pace(true).still() && past.pace(false).still());
    // Forty five updates a second, the player stands and the target walks north at 90 units a second.
    auto walk = [&](Word i, unsigned long long ms) { auto p = him; p.y += 2.0f * static_cast<float>(i); past.add(i, me, p, ms); };
    walk(1, 1000);
    assert(past.pace(false).still());
    for (Word i = 2; i <= 20; ++i)
        walk(i, 1000 + (i - 1) * 1000 / 45);
    assert(past.pace(true).still());
    assert(std::fabs(past.pace(false).north - 90) < 3 && std::fabs(past.pace(false).east) < 0.01f);
    // It stops within the window and not at the first equal update.
    auto last = him;
    last.y += 40;
    past.add(21, me, last, 1445);
    assert(!past.pace(false).still());
    for (Word i = 22; i <= 32; ++i)
        past.add(i, me, last, 1445 + (i - 21) * 22);
    assert(past.pace(false).still());
    // A jump is another place, not a pace. Neither is a tremble.
    last.y += 300;
    past.add(33, me, last, 1700);
    assert(past.pace(false).still());
    past.clear();
    past.add(1, me, him, 1000);
    last = him;
    last.x += 0.5f;
    past.add(2, me, last, 1100);
    assert(past.pace(false).still());
    // Shoved to and fro beside the other one, 25 units a second. Steps would turn around all the time.
    past.clear();
    past.add(1, me, him, 1000);
    last = him;
    last.x += 2.5f;
    past.add(2, me, last, 1100);
    assert(past.pace(false).still());
    // A slow walk still counts.
    last.x = him.x + 5;
    past.add(3, me, last, 1110);
    assert(std::fabs(past.pace(false).east - 45) < 1);
    // Two updates at the same moment and a long gap give no pace either.
    past.clear();
    last.x += 5;
    past.add(1, me, him, 1000);
    past.add(2, me, last, 1000);
    assert(past.pace(false).still());
    past.add(3, me, him, 9000);
    assert(past.pace(false).still());
}
}

int main()
{
    paces();
    wholeOrNothing();
    turns();
    remembers();
}
