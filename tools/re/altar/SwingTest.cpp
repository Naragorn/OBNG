#include "Swing.h"
#include <cassert>
#include <initializer_list>

using namespace altar::swing;

namespace {
const World room { 52, altar::loop::roomId, 3, altar::loop::playerId, 2, altar::loop::npcId, 4 };
const Pose me { 80, 322, 613, -154 }, him { 16, 348, 510, -154 };

// The latest swing on screen and the last one that touched.
Note note(Word swing, Word contact, World world = room)
{
    return seal({ world, swing, contact, him, me, 0 });
}

void counts()
{
    Attacks a;
    assert(a.observe(false, 0, false).serial == 0);
    assert(a.observe(true, 20, true).serial == 1);
    const auto same = a.observe(true, 20, true);
    assert(same.serial == 1 && same.group == 20 && same.drawn == 1);
    assert(a.observe(false, 20, true).serial == 1);
    assert(a.observe(true, 21, true).serial == 2);
    // Another attack without a pause that one sample per update could see.
    assert(a.observe(true, 22, true).serial == 3);
    a.landed();
    assert(a.observe(true, 22, true).serial == 4);
    // Block, spell and bow use the same action number.
    for (const Word other : { 19u, 27u, 29u, 34u, 255u }) {
        assert(a.observe(true, other, true).serial == 4);
        assert(a.observe(false, 0, true).serial == 4);
    }
}

void shows()
{
    Show s;
    // What began before the pair followed is not played late.
    auto o = s.observe({ 7, 20, 1 }, true, 0);
    assert(o.draw && !o.strike && !s.current());
    o = s.observe({ 7, 20, 1 }, true, 0);
    assert(!o.draw && !o.strike);
    o = s.observe({ 8, 21, 1 }, true, 0);
    assert(!o.draw && o.strike && s.current() == 8);
    assert(!s.observe({ 8, 21, 1 }, true, 0).strike);
    // Missed while the pair was not in place. It stays missed.
    assert(!s.observe({ 9, 20, 1 }, false, 0).strike && !s.current());
    assert(!s.observe({ 9, 20, 1 }, true, 0).strike && !s.current());
    // An order that is no attack is never passed to the game.
    assert(!s.observe({ 10, 29, 1 }, true, 0).strike && !s.current());
    assert(s.observe({ 10, 29, 0 }, true, 0).draw);
    s.observe({ 11, 20, 1 }, true, 0);
    s.restart();
    assert(!s.current());
    o = s.observe({ 12, 20, 0 }, true, 0);
    assert(o.draw && !o.strike);
}

void touchesOnce()
{
    Show s;
    s.observe({ 1, 20, 1 }, true, 0);
    assert(!s.touch(500));
    s.observe({ 2, 20, 1 }, true, 1000);
    assert(s.touch(1300) == 2 && s.touched() == 2 && !s.touch(1310));
    s.observe({ 3, 20, 1 }, true, 2000);
    assert(s.touched() == 2 && s.touch(2300) == 3);
}

void lateTouch()
{
    // Measured: swings 432 ms apart whose contact came 62 ms into the next one.
    Show s;
    s.observe({ 1, 20, 1 }, true, 0);
    s.observe({ 2, 21, 1 }, true, 1000);
    s.observe({ 3, 20, 1 }, true, 1432);
    assert(s.touch(1494) == 2 && s.touched() == 2);
    // The new swing keeps its own contact.
    assert(s.touch(1494 + 300) == 3);
    // Too early for swing 4 and swing 3 has already touched.
    s.observe({ 4, 21, 1 }, true, 1900);
    assert(!s.touch(1950) && s.touch(2200) == 4);
    // A swing that was never shown cannot have touched.
    s.observe({ 5, 21, 1 }, false, 2400);
    s.observe({ 6, 21, 1 }, true, 2800);
    assert(!s.touch(2850) && s.touch(3100) == 6);
}

void unseenIsNative()
{
    Judge j;
    assert(!j.hold(1, 100, true));
    j.hear(note(1, 0), room, 90);
    assert(!j.hold(2, 100, true)); // Another swing than the shown one.
    assert(!j.hold(0, 100, true));
    assert(j.poll(100) == Call::none);
}

void decides()
{
    Judge j;
    j.hear(note(1, 0), room, 90);
    assert(j.hold(1, 100, true));
    assert(j.poll(101) == Call::wait);
    j.hear(note(1, 1), room, 110);
    assert(j.poll(110) == Call::contact && j.heavy());
    assert(j.settled() == 1 && j.contact().to.x == me.x);
    assert(j.poll(111) == Call::none);
    // The same report again does not strike again.
    j.hear(note(1, 1), room, 112);
    assert(j.poll(112) == Call::none && !j.hold(1, 113, false));
    // The contact came first.
    j.hear(note(2, 2), room, 120);
    assert(j.poll(120) == Call::none);
    assert(j.hold(2, 121, false) && j.poll(121) == Call::contact && !j.heavy());
}

void misses()
{
    Judge j;
    j.hear(note(5, 0), room, 90);
    assert(j.hold(5, 100, false));
    assert(j.poll(100 + Judge::patience) == Call::wait);
    assert(j.poll(101 + Judge::patience) == Call::miss && j.settled() == 5);
    j.hear(note(5, 5), room, 140);
    assert(j.poll(102 + Judge::patience) == Call::none);
}

void overlaps()
{
    Judge j;
    j.hear(note(6, 0), room, 190);
    assert(j.hold(6, 200, false));
    // The next swing is on screen. A contact of the one before can still come for a moment.
    j.hear(note(7, 0), room, 205);
    assert(j.poll(205) == Call::wait && j.poll(205 + Judge::grace) == Call::wait);
    j.hear(note(7, 6), room, 210);
    assert(j.poll(210) == Call::contact && j.settled() == 6);
    assert(j.hold(7, 220, false) && j.poll(220) == Call::wait);
    // The announcement of swing 8 replaced the contact report of swing 7 before it was read.
    j.hear(note(8, 7), room, 226);
    assert(j.poll(226) == Call::contact && j.settled() == 7);
    // Nothing came. The next swing closes it before its own hit moment.
    assert(j.hold(8, 240, false));
    j.hear(note(9, 7), room, 245);
    assert(j.poll(246 + Judge::grace) == Call::miss && j.settled() == 8);
    assert(j.hold(9, 256, false));
    // A later contact than the awaited one ends the wait as well.
    j.hear(note(10, 10), room, 258);
    assert(j.poll(258) == Call::miss && j.settled() == 9);
}

void foreign()
{
    Judge j;
    auto other = room;
    ++other.epoch;
    j.hear(note(1, 1, other), room, 5);
    j.hear(note(1, 1, {}), {}, 5);
    auto torn = note(1, 1);
    torn.swing = 2;
    j.hear(torn, room, 5);
    assert(!j.hold(1, 10, false) && !j.hold(2, 10, false));
    j.hear(note(1, 0), room, 9);
    assert(j.hold(1, 10, false));
    j.clear();
    assert(j.poll(11) == Call::none && !j.hold(1, 12, false));
}
} // namespace

int main()
{
    counts();
    shows();
    touchesOnce();
    lateTouch();
    unseenIsNative();
    decides();
    misses();
    overlaps();
    foreign();
}
