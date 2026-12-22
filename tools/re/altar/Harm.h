#pragma once
#include "Stream.h"

// What the player lost. Viblivion counts it, Remastered shows the bar and one reaction for each blow.
namespace altar { namespace harm {
using loop::Word;
using stream::Harm;

// The filled part of the bar as Viblivion's own HUD computes it, from whole points.
inline float part(float now, float full)
{
    if (!(full > 0) || !(now > 0)) return 0;
    const float value = std::floor(now) / full;
    return value < 1 ? value : 1;
}

// What a blow took of the health there was before it.
inline float share(float loss, float left)
{
    const float before = loss + (left > 0 ? left : 0);
    return loss > 0 && before > 0 ? loss / before : 0;
}

inline bool sound(const Harm& h) { return h.part >= 0 && h.part <= 1 && h.loss >= 0; }

// Viblivion: one number for each blow of the target that cost health.
class Wounds {
    Word hits = 0;
    float loss = 0;
public:
    void took(float before, float after) {
        if (!(before > after)) return;
        ++hits;
        loss = before - after;
    }
    Harm state(float part) const { return { part, hits, loss }; }
};

// Remastered: whether this frame brings a blow that has to be shown.
class Flinch {
    Word seen = 0;
    bool known = false;
public:
    void restart() { *this = {}; }
    bool observe(const Harm& h, bool inPlace) {
        if (!sound(h)) return false;
        const bool next = known && h.hits != seen;
        known = true;
        seen = h.hits;
        return next && inPlace;
    }
};
} }
