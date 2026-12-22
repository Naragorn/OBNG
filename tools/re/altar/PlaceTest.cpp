#include "Place.h"
#include <cassert>
#include <initializer_list>
#include <limits>

using namespace altar::place;

const Local local { 52, 1, 1, 1 };
const Pose me { 201, 322, 613, -147.7f }, him { 16, 348, 510, -147.8f };

Order order(Word tick = 10)
{
    return { local, { 52, altar::loop::roomId, 3, altar::loop::playerId, 2, altar::loop::npcId, 4 }, tick,
        { 80, 327, 593, -154.2f }, { 15, 353, 490, -153.9f } };
}

void follows()
{
    Follow f;
    assert(f.settled());
    assert(f.observe(local, me, him) == Verdict::none);
    const auto o = order();
    assert(f.take(o, local, false, me, him) == Verdict::moving);
    assert(!f.settled() && f.movesPlayer(me) && f.movesTarget(him));
    // Each actor is confirmed on its own. The local ground height is kept.
    const Pose near { 201, 327.5f, 593, -147.7f }, hit { 16, 353, 490.5f, -147.8f };
    assert(!f.movesPlayer(near));
    assert(f.observe(local, near, him) == Verdict::moving);
    assert(!f.settled());
    assert(f.observe(local, near, hit) == Verdict::there);
    assert(f.settled() && !f.movesPlayer(me));
    assert(f.take(o, local, false, near, hit) == Verdict::stale);
    assert(f.take(order(9), local, false, near, hit) == Verdict::stale);
    assert(f.take(order(11), local, false, near, hit) == Verdict::moving);
    assert(!f.movesPlayer(near) && !f.movesTarget(hit));
}

void refuses()
{
    Follow f;
    auto o = order();
    assert(f.take(o, local, true, me, him) == Verdict::swinging);
    for (auto field : { &Local::session, &Local::epoch, &Local::source, &Local::target }) {
        auto other = local;
        ++(other.*field);
        assert(f.take(o, other, false, me, him) == Verdict::unbound);
        other.*field = 0;
        auto same = o;
        same.binding = other;
        assert(f.take(same, other, false, me, him) == Verdict::unbound);
    }
    o.world.session = 53;
    assert(f.take(o, local, false, me, him) == Verdict::unbound);
    o = order();
    o.world.targetLife = 0;
    assert(f.take(o, local, false, me, him) == Verdict::unbound);
    for (float bad : { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), 0.f })
        for (auto field : { &Pose::hp, &Pose::x, &Pose::y, &Pose::z })
            for (auto who : { &Order::player, &Order::target }) {
                o = order();
                o.*who.*field = bad;
                assert(f.take(o, local, false, me, him) == Verdict::outside);
            }
    o = order();
    auto far = him;
    far.y = 325; // The actor stands somewhere else entirely.
    assert(f.take(o, local, false, me, far) == Verdict::distant);
    far = him;
    far.z = -476;
    assert(f.take(o, local, false, me, far) == Verdict::distant);
    far.z = std::numeric_limits<float>::quiet_NaN();
    assert(f.take(o, local, false, me, far) == Verdict::distant);
    assert(f.settled());
    // None of the refusals used up the number.
    assert(f.take(o, local, false, me, him) == Verdict::moving);
}

void loses()
{
    Follow f;
    assert(f.take(order(), local, false, me, him) == Verdict::moving);
    for (unsigned i = 1; i < patience; ++i)
        assert(f.observe(local, me, him) == Verdict::moving);
    assert(f.observe(local, me, him) == Verdict::lost);
    assert(f.observe(local, me, him) == Verdict::none);
    assert(!f.settled());
    // Arriving later does not open the swing again, a new order does.
    const auto o = order(11);
    assert(f.observe(local, o.player, o.target) == Verdict::none && !f.settled());
    assert(f.take(o, local, false, o.player, o.target) == Verdict::moving);
    assert(f.observe(local, o.player, o.target) == Verdict::there && f.settled());

    assert(f.take(order(12), local, false, me, him) == Verdict::moving);
    auto next = local;
    ++next.epoch;
    assert(f.observe(next, me, him) == Verdict::unbound);
    assert(f.settled() && !f.movesTarget(him));
}

int main()
{
    follows();
    refuses();
    loses();
}
