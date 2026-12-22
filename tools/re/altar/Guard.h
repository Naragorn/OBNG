#pragma once
#include "Stream.h"
#include <initializer_list>

// Blocking. Viblivion decides who has the guard up and what a blow on it is worth, Remastered shows both.
namespace altar { namespace guard {
using loop::Word;
using stream::Guard;
using stream::Parry;

constexpr Word mine = 1, his = 2; // The player's and the target's bit.
inline Word raised(bool player, bool target) { return (player ? mine : 0) | (target ? his : 0); }

inline bool sound(const Parry& p) { return p.part >= 0 && p.part <= 1 && p.loss >= 0; }
inline bool sound(const Guard& g) { return g.up <= (mine | his) && sound(g.player) && sound(g.target); }

// Viblivion: one number for each blow that ended on this one's guard.
class Parries {
    Parry last {};
public:
    void took(float part, float before, float after, bool recoil) {
        last = { last.hits + 1, part, before > after ? before - after : 0, recoil };
    }
    const Parry& state() const { return last; }
};

// Remastered: what the latest frame asks for.
class Shield {
    Guard seen {};
    bool known = false;
public:
    struct Side { bool turn, up, parry; };
    struct Order { Side player, target; };
    void restart() { *this = {}; }
    Word up() const { return seen.up; }
    Order observe(const Guard& g, bool inPlace) {
        if (!sound(g)) return {};
        const auto side = [&](Word bit, const Parry& now, const Parry& before) {
            return Side { !known || ((g.up ^ seen.up) & bit), (g.up & bit) != 0,
                known && inPlace && now.hits != before.hits };
        };
        const Order order { side(mine, g.player, seen.player), side(his, g.target, seen.target) };
        seen = g;
        known = true;
        return order;
    }
};
} }
