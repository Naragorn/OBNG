#pragma once
#include "RoundTrip.h"

// What the presentation may still decide for an actor that Viblivion owns. Nothing about health.
namespace altar::own
{
using loop::Key;
using loop::Local;
using loop::Pose;
using loop::Word;

constexpr Word actors[] { 0x14, 0x1fc43, 0x1cb97 };

inline bool owned(Word id)
{
    for (const auto a : actors)
        if (a == id)
            return true;
    return false;
}

enum class Route : Word { original, drop, capture };

// Either end is enough. A blow by or on an owned actor is never resolved locally.
inline Route route(Word source, Word target)
{
    return owned(source) || owned(target) ? Route::drop : Route::original;
}

// The 76-byte contact that the relay already checks. Key, actual pair, both poses.
struct Report {
    Key key;
    Word source, target;
    Pose from, to;
};
static_assert(sizeof(Report) == 76, "Private contact layout");

// One report for one armed swing. The caller has just read all of these on the TES thread.
class Contacts {
    Word newest = 0;
public:
    Route observe(Word source, Word target, bool bound, const Key* armed, Local current)
    {
        const auto fallback = route(source, target);
        if (!bound || !armed || source != loop::playerId || target != loop::npcId || !armed->world.valid()
            || armed->world.session != current.session || !current.epoch || !current.source || !current.target
            || armed->swing <= newest)
            return fallback;
        newest = armed->swing;
        return Route::capture;
    }
};
} // namespace altar::own
