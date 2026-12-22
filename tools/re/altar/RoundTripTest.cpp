#include "RoundTrip.h"
#include <cassert>
#include <initializer_list>
#include <limits>

using namespace altar::loop;

namespace {
const World room { 51, 0x260df, 1, 0x14, 2, 0x1fc43, 3 };
const Pose start { 16, 348, 510, -154 };
const Pose finalPose { 15, 358, 470, -154 };
const Local local { 51, 1, 1, 1 };

void acceptedOnce()
{
    Authority source;
    const auto key = source.begin(room, 76);
    assert(key.swing == 1 && key.tick == 76 && key.world == room);
    assert(!source.begin(room, 77).swing);
    assert(source.report(key, room, 93, true) == Status::apply);
    assert(source.report(key, room, 93, true) == Status::pending);
    assert(!source.begin(room, 94).swing);
    assert(source.finish(key, room, finalPose, 3));
    assert(!source.finish(key, room, start, 8));
    assert(source.report(key, room, 500, false) == Status::accepted);
    const auto next = source.begin(room, 501);
    assert(next.swing == 2);
    assert(source.report(key, room, 502, true) == Status::accepted);
    assert(source.saved(key)->pose.y == 470);
    assert(source.report(next, room, 503, false) == Status::rejected);
    assert(source.report(next, room, 504, true) == Status::rejected);
}

void staleAndMismatched()
{
    for (auto field : { &World::session, &World::cell, &World::epoch, &World::source,
                        &World::sourceLife, &World::target, &World::targetLife }) {
        Authority source;
        const auto key = source.begin(room, 100);
        auto wrong = key;
        ++(wrong.world.*field);
        assert(source.report(wrong, room, 105, true) == Status::invalid);
        assert(source.report(key, wrong.world, 105, true) == Status::invalid);
        assert(source.report(key, room, 107, true) == Status::invalid);
    }
    Authority source;
    assert(!source.begin({}, 5).swing);
    const auto key = source.begin(room, 77);
    auto wrong = key;
    ++wrong.tick;
    assert(source.report(wrong, room, 90, true) == Status::invalid);
    wrong = key;
    ++wrong.swing;
    assert(source.report(wrong, room, 90, true) == Status::invalid);
    assert(source.report(key, room, 77 + maxAge + 1, true) == Status::rejected);
    auto next = source.begin(room, 800);
    assert(source.report(next, room, 799, true) == Status::rejected);
    next = source.begin(room, 808);
    assert(source.report(next, room, 809, true) == Status::apply);
    source.retire();
    assert(!source.finish(next, room, finalPose, 3));
    assert(source.report(next, room, 810, true) == Status::invalid);
    assert(source.begin(room, 812).swing > next.swing);
}

void presentation()
{
    Authority source;
    const auto key = source.begin(room, 10);
    Reply yes { key, Status::accepted, finalPose, 3 };
    Display view;
    assert(!view.take(yes, local));
    assert(!view.open());
    assert(!view.arm(key, Local {51, 1, 0, 1}));
    assert(!view.arm(key, Local {52, 1, 1, 1}));
    assert(view.arm(key, local) && view.open() && *view.open() == key);
    assert(!view.take({key, Status::pending, start, 3}, local));
    assert(!view.take({key, Status::accepted, finalPose, 0}, local));
    assert(!view.arm(key, local));
    auto wrong = yes;
    ++wrong.key.world.sourceLife;
    assert(!view.take(wrong, local));
    wrong = yes;
    wrong.pose.x = std::numeric_limits<float>::quiet_NaN();
    assert(!view.take(wrong, local));
    // Outside the box for a single placement an accepted hit still counts. It only is no place to send.
    yes.pose = {15, 620, 120, -154};
    assert(!safe(yes.pose, yes.loss) && view.take(yes, local));
    assert(!view.open());
    assert(!view.take(yes, local));
    assert(!view.arm(key, local));
    ++yes.key.swing;
    assert(view.arm(yes.key, local));
    auto no = yes;
    no.status = Status::rejected;
    assert(!view.take(no, local));
    assert(!view.take(yes, local));
    for (auto field : { &Local::session, &Local::epoch, &Local::source, &Local::target }) {
        ++yes.key.swing;
        assert(view.arm(yes.key, local));
        auto changed = local;
        ++(changed.*field);
        assert(!view.take(yes, changed));
        assert(!view.take(yes, local));
    }
    ++yes.key.swing;
    assert(view.arm(yes.key, local));
    view.observe({});
    assert(!view.take(yes, local));
}

void stopAfterMotion()
{
    Settle sample;
    sample.start(100, start);
    // Flat samples before an impulse do not finish the observation window.
    for (Word i = 101; i < 118; ++i) assert(!sample.ready(i, start));
    for (Word i = 118; i < 152; ++i)
        assert(!sample.ready(i, {15, 350, 510.0f - (i - 118), -154}));
    assert(!sample.ready(152, finalPose));
    assert(!sample.ready(153, finalPose));
    assert(!sample.ready(154, finalPose));
    assert(!sample.ready(155, finalPose));
    assert(sample.ready(156, finalPose));
    assert(sample.stable());

    sample.start(200, start);
    for (Word i = 201; i < 218; ++i) assert(!sample.ready(i, start));
    assert(sample.ready(218, start) && sample.stable());
    sample.start(300, start);
    for (Word i = 301; i < 300 + maxAge; ++i)
        assert(!sample.ready(i, {15, 350, 480.0f - (i - 300), -154}));
    assert(sample.ready(300 + maxAge, finalPose));
    assert(!sample.stable());
}

void incomplete()
{
    Display view;
    Authority source;
    auto key = source.begin(room, 1);
    assert(view.arm(key, local));
    assert(source.report(key, room, 5, true) == Status::apply);
    assert(source.finish(key, room, finalPose, 3, false));
    assert(source.report(key, room, 200, true) == Status::unsettled);
    assert(!view.take(*source.saved(key), local));
    assert(!view.take({key, Status::accepted, finalPose, 3}, local));
    assert(view.arm(source.begin(room, 201), local));
}

void limits()
{
    Authority source;
    for (Word i = 1; i <= 8; ++i) {
        const auto key = source.begin(room, i);
        assert(key.swing == i);
        assert(source.report(key, room, i + maxAge, true) == Status::apply);
        assert(source.finish(key, room, finalPose, 1));
        source.retire();
        assert(!source.saved(key));
    }
    assert(!source.begin(room, 1000).swing);
    assert(!safe(finalPose, std::numeric_limits<float>::quiet_NaN()));
    assert(!safe({15, 349, 612, -154}, 3));
    assert(!safe({0, 349, 512, -154}, 3));
}

void spatialChecks()
{
    Pose player { 100, 322, 613, -154 };
    assert(matches(player, start, player, start));
    auto stale = start;
    stale.x += 40;
    assert(!matches(player, start, player, stale));
    stale.z = std::numeric_limits<float>::infinity();
    assert(!matches(player, start, player, stale));
    assert(!matches(player, start, stale, start));
    assert(!matches(player, stale, player, stale));
}
}

int main()
{
    acceptedOnce();
    staleAndMismatched();
    presentation();
    limits();
    incomplete();
    stopAfterMotion();
    spatialChecks();
}
