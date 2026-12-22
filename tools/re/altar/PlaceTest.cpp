#include "Place.h"
#include <cassert>
#include <initializer_list>
#include <limits>

using namespace altar::place;

namespace {
const Local local { 52, 1, 1, 1 };
const World room { 52, altar::loop::roomId, 3, altar::loop::playerId, 2, altar::loop::npcId, 4 };
const Grant grant { local, room };
// Same places, the other build's ground height.
const Stand me { { 201, 322, 613, -147.7f }, 6 }, him { { 16, 348, 510, -147.8f }, 0 };

Frame frame(Word tick = 10, float walked = 0)
{
    return altar::stream::seal(
        { room, tick, { { 80, 322, 613 - walked, -154.2f }, 5.9f }, { { 15, 348, 510 - walked, -153.9f }, 0.2f }, {}, {}, {}, 0 });
}

Stand shown(Stand s, float z)
{
    s.at.z = z;
    return s;
}

Track joined()
{
    Track t;
    assert(t.join(grant, local) == Verdict::moving);
    return t;
}

void walks()
{
    auto t = joined();
    assert(!t.following());
    auto a = me, b = him;
    // Every frame moves both by five units and the reading is one step behind.
    for (Word i = 0; i < 30; ++i) {
        const auto f = frame(10 + i, 5.0f * static_cast<float>(i));
        const auto s = t.step(f, local, 1000 + 33 * i, a, b);
        assert(s.player && s.target);
        assert(s.verdict == (i ? Verdict::there : Verdict::moving));
        assert(t.following() == (i > 0));
        assert(t.wanted().tick == f.tick);
        a = shown(f.player, -147.7f);
        b = shown(f.target, -147.8f);
    }
    // Standing pair: nothing is sent again.
    const auto s = t.step(t.wanted(), local, 2000, a, b);
    assert(s.verdict == Verdict::there && !s.player && !s.target);
    // Only a turn is still a movement, and only for the one who turned.
    auto f = t.wanted();
    ++f.tick;
    f.player.yaw = 5;
    const auto turned = t.step(altar::stream::seal(f), local, 2033, a, b);
    assert(turned.player && !turned.target);
    // The heading may come back in another turn of the circle.
    a.yaw = 5 - 6.2831853f;
    assert(!t.step(altar::stream::seal(f), local, 2066, a, b).player);
    assert(t.following());
}

void refusesGrant()
{
    for (auto field : { &Local::session, &Local::epoch, &Local::source, &Local::target }) {
        Track t;
        auto other = local;
        ++(other.*field);
        assert(t.join(grant, other) == Verdict::unbound);
        other.*field = 0;
        auto same = grant;
        same.binding = other;
        assert(t.join(same, other) == Verdict::unbound);
        assert(t.step(frame(), local, 1000, me, him).verdict == Verdict::none);
    }
    Track t;
    auto bad = grant;
    bad.world.session = 53;
    assert(t.join(bad, local) == Verdict::unbound);
    bad = grant;
    bad.world.targetLife = 0;
    assert(t.join(bad, local) == Verdict::unbound);
}

void ends(Frame f, Local current, Verdict why, Stand a = me, Stand b = him)
{
    auto t = joined();
    t.step(frame(), local, 1000, me, him);
    t.step(frame(), local, 1033, shown(frame().player, -147.7f), shown(frame().target, -147.8f));
    assert(t.following());
    const auto s = t.step(f, current, 1066, a, b);
    assert(s.verdict == why && !s.player && !s.target && !t.following());
    // Only a new grant starts it again.
    assert(t.step(frame(50), local, 1100, me, him).verdict == Verdict::none);
    assert(t.join(grant, local) == Verdict::moving);
    assert(t.step(frame(51), local, 1133, me, him).player);
}

void endsForGood()
{
    auto next = local;
    ++next.epoch;
    ends(frame(11), next, Verdict::unbound);
    ends(frame(11), {}, Verdict::unbound);
    auto f = frame(11);
    ++f.world.targetLife;
    ends(altar::stream::seal(f), local, Verdict::unbound);
    for (float bad : { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), 0.f })
        for (auto field : { &Pose::hp, &Pose::x, &Pose::y, &Pose::z })
            for (auto who : { &Frame::player, &Frame::target }) {
                f = frame(11);
                (f.*who).at.*field = bad;
                // Zero is a place like any other, but no health.
                if (bad == 0 && field != &Pose::hp)
                    ends(altar::stream::seal(f), local, Verdict::distant);
                else
                    ends(altar::stream::seal(f), local, Verdict::outside);
            }
    // The room has no box. The way per step and the height decide, so he may walk anywhere in it.
    auto t = joined();
    auto a = me, b = him;
    for (Word i = 0; i < 20; ++i) {
        auto w = frame(10 + i);
        w.target.at.x += 20.0f * static_cast<float>(i);
        w.target.at.y -= 20.0f * static_cast<float>(i);
        assert(t.step(altar::stream::seal(w), local, 1000 + 66 * i, a, b).target);
        a = shown(w.player, -147.7f);
        b = shown(w.target, -147.8f);
    }
    assert(t.following());
    f = frame(11);
    f.target.yaw = std::numeric_limits<float>::quiet_NaN();
    ends(altar::stream::seal(f), local, Verdict::outside);
    // A jump is another scene, not a movement.
    f = frame(11);
    f.target.at.y = 345;
    ends(altar::stream::seal(f), local, Verdict::distant);
    auto fallen = him;
    fallen.at.z = -476;
    ends(frame(11), local, Verdict::distant, me, fallen);
    fallen.at.z = std::numeric_limits<float>::quiet_NaN();
    ends(frame(11), local, Verdict::distant, me, fallen);
}

void owns()
{
    Track t;
    assert(!t.leads());
    t.join(grant, local);
    assert(!t.leads()); // Nothing was sent yet.
    t.step(frame(), local, 1000, me, him);
    assert(t.leads());
    t.step(altar::stream::seal({ {}, 12, {}, {}, {}, {}, {}, 0 }), local, 1033, me, him);
    assert(t.leads()); // A pause does not hand the place back.
    t.step(frame(13), {}, 1066, me, him);
    assert(!t.leads());
}

void pauses()
{
    auto t = joined();
    t.step(frame(), local, 1000, me, him);
    const auto a = shown(frame().player, -147.7f), b = shown(frame().target, -147.8f);
    assert(t.step(frame(), local, 1033, a, b).verdict == Verdict::there);
    // A torn or older frame changes nothing.
    auto torn = frame(11, 9);
    torn.player.at.x += 1;
    assert(t.step(torn, local, 1066, a, b).verdict == Verdict::there && t.wanted().tick == 10);
    assert(t.step(frame(9, 9), local, 1100, a, b).verdict == Verdict::there && t.wanted().tick == 10);
    // The authority loads or has a menu open. Nobody moves and no swing may start.
    const auto none = altar::stream::seal({ {}, 12, {}, {}, {}, {}, {}, 0 });
    auto s = t.step(none, local, 1133, a, b);
    assert(s.verdict == Verdict::paused && !s.player && !s.target && !t.following());
    // The same after half a second without a new frame.
    s = t.step(frame(13), local, 1166, a, b);
    assert(s.verdict == Verdict::there && t.following());
    s = t.step(frame(13), local, 1166 + silence + 1, a, b);
    assert(s.verdict == Verdict::stale && !s.player && !t.following());
    s = t.step(frame(14, 3), local, 1800, a, b);
    assert(s.player && s.target && t.following());
}

void loses()
{
    auto t = joined();
    for (unsigned i = 0; i < patience; ++i)
        assert(t.step(frame(10 + i, 40), local, 1000 + 33 * i, me, him).verdict == Verdict::moving);
    const auto s = t.step(frame(90, 40), local, 3000, me, him);
    assert(s.verdict == Verdict::lost && !s.player && !t.following());
    assert(t.step(frame(91), local, 3033, me, him).verdict == Verdict::none);
}
}

int main()
{
    walks();
    refusesGrant();
    endsForGood();
    owns();
    pauses();
    loses();
}
