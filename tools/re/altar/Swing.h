#pragma once
#include "Stream.h"

// The target's own attacks. Viblivion starts them and decides, Remastered shows them and reports a contact.
// A swing that Remastered did not show is Viblivion's alone.
namespace altar { namespace swing {
using loop::Pose;
using loop::Word;
using loop::World;
using stream::Act;

// Melee attack groups, numbered alike in both games. Two light ones, five power attacks.
constexpr Word lowest = 20, highest = 26;
inline bool melee(Word group) { return group >= lowest && group <= highest; }

// From Remastered: the latest swing on screen and the last one that touched the player.
struct Note {
    World world;
    Word swing, contact;
    Pose from, to; // The striking target and the player.
    Word check;
};
static_assert(sizeof(Note) == 72, "Private note layout");

inline Note seal(Note n)
{
    n.check = stream::hash(&n, offsetof(Note, check));
    return n;
}
inline bool whole(const Note& n) { return n.swing && n.check == stream::hash(&n, offsetof(Note, check)); }

// Viblivion: gives every attack of the target a number, one sample per update.
class Attacks {
    Act act {};
    bool busy = false;
public:
    Act observe(bool attacking, Word group, bool drawn) {
        const bool now = attacking && melee(group);
        if (now && !(busy && group == act.group)) {
            ++act.serial;
            act.group = group;
        }
        busy = now;
        act.drawn = drawn;
        return act;
    }
    // The next attack can begin in the same update as this one's hit.
    void landed() { busy = false; }
    Word serial() const { return act.serial; }
};

// Remastered: what has to be started for the latest frame, and whose contact it was.
class Show {
    Word seen = 0, shown = 0, before = 0, last = 0, drawn = 0;
    std::uint64_t since = 0;
    bool known = false;
public:
    struct Order { bool draw, strike; };
    // Milliseconds. Swings follow each other without a pause and the picture runs behind the order, so a
    // contact this early is the end of the swing before. Measured: 28 to 162 there, 199 and more for its own.
    static constexpr std::uint64_t early = 180;
    void restart() { *this = {}; }
    Order observe(const Act& a, bool inPlace, std::uint64_t now) {
        const bool next = known && a.serial != seen, strike = next && inPlace && melee(a.group);
        const bool draw = !known || a.drawn != drawn;
        if (next) {
            before = shown;
            shown = strike ? a.serial : 0;
            since = now;
        }
        known = true;
        seen = a.serial;
        drawn = a.drawn;
        return { draw, strike };
    }
    Word current() const { return shown; }
    Word touched() const { return last; }
    // The swing this contact belongs to, zero for any but its first.
    Word touch(std::uint64_t now) {
        const Word swing = now - since < early ? before : shown;
        if (!swing || swing <= last) return 0;
        return last = swing;
    }
};

enum class Call : Word { none, wait, contact, miss };

// Viblivion: keeps its own hit moment back until the contact of the same swing is known.
class Judge {
    Note note {}, blow {};
    Word held = 0, since = 0, done = 0, announced = 0;
    bool power = false;
public:
    // Updates. As far back as the pair's places are remembered, and Show::early with one round to spare.
    static constexpr Word patience = 30, grace = 9;
    void clear() { *this = {}; }
    void hear(const Note& n, World world, Word now) {
        if (!whole(n) || !world.valid() || !(n.world == world) || n.swing < note.swing) return;
        if (n.swing != note.swing) announced = now;
        if (n.contact != note.contact) blow = n;
        note = n;
    }
    // False: nobody shows this swing, so the caller goes on as always.
    // One that still waits here is a miss: the next one has already come to its own hit moment.
    bool hold(Word swing, Word now, bool useAnimMult) {
        if (!swing || swing != note.swing || swing == done) return false;
        held = swing;
        since = now;
        power = useAnimMult;
        return true;
    }
    Call poll(Word now) {
        if (!held) return Call::none;
        const bool contact = note.contact == held;
        const bool passed = note.contact > held || (note.swing > held && now - announced > grace);
        if (!contact && !passed && now - since <= patience) return Call::wait;
        done = held;
        held = 0;
        return contact ? Call::contact : Call::miss;
    }
    Word settled() const { return done; }
    const Note& contact() const { return blow; }
    bool heavy() const { return power; }
};
} }
