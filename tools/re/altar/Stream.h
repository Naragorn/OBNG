#pragma once
#include "RoundTrip.h"
#include <cmath>
#include <cstddef>

// One frame per update from Viblivion: where its pair stands and which way it looks.
namespace altar { namespace stream {
using loop::Pose;
using loop::Word;
using loop::World;

struct Stand { Pose at; float yaw; }; // Radians, clockwise from north, as both engines store it.
struct Frame { World world; Word tick; Stand player, target; Word check; };
static_assert(sizeof(Frame) == 76, "Private stream layout");

inline Word sum(const Frame& f)
{
    const auto* bytes = reinterpret_cast<const unsigned char*>(&f);
    Word hash = 2166136261u;
    for (unsigned i = 0; i < offsetof(Frame, check); ++i) hash = (hash ^ bytes[i]) * 16777619u;
    return hash;
}

inline Frame seal(Frame f)
{
    f.check = sum(f);
    return f;
}

// The writer does not wait for the reader. A torn copy fails here whatever order it was copied in.
inline bool whole(const Frame& f) { return f.tick && f.check == sum(f); }

inline float turn(float a, float b) { return std::fabs(std::remainder(a - b, 6.2831853f)); }

// The authority's own recent past. A contact arrives some updates late and the pair may have moved on.
class History {
    struct Entry { Word tick; Pose player, target; } entries[32] {};
public:
    static constexpr Word reach = 30; // Updates, two thirds of a second at 45 per second.
    void clear() { for (auto& e : entries) e = {}; }
    void add(Word tick, Pose player, Pose target) { entries[tick % 32] = { tick, player, target }; }
    bool saw(Word now, Pose from, Pose to) const {
        for (const auto& e : entries)
            if (e.tick && e.tick <= now && now - e.tick <= reach && loop::matches(e.player, e.target, from, to))
                return true;
        return false;
    }
};
} }
