#pragma once
#include "Stream.h"
#include <initializer_list>

// Positions and headings come from Viblivion, one frame at a time. The presentation only follows.
namespace altar::place
{
using loop::Local;
using loop::Pose;
using loop::Word;
using loop::World;
using stream::Frame;
using stream::Stand;

constexpr float farthest = 160; // From the shown place to the next one. More is another scene, not a movement.
constexpr float height = 12; // The two builds return different ground heights in this room.
constexpr float close = 12; // One sample of running at 15 frames per second. A swing needs the pair this near.
constexpr float aligned = 0.2f;
constexpr float still = 0.05f, straight = 0.002f; // Below this nothing is sent.
constexpr unsigned patience = 20; // Steps in a row without reaching the last frame.
constexpr unsigned long long silence = 500; // Milliseconds without a new frame.

struct Grant {
    Local binding;
    World world;
};
static_assert(sizeof(Grant) == 44, "Private grant layout");

// The numbers are in recorded logs. 2 belonged to the single orders before this stream.
enum class Verdict : Word { none, unbound, stale = 3, outside, distant, moving, there, lost, paused };

struct Step {
    Verdict verdict;
    bool player, target;
};

inline float apart(Pose a, Pose b)
{
    const float x = a.x - b.x, y = a.y - b.y;
    return x * x + y * y;
}

// The authority knows where its actors may walk. Only what is no place at all is refused here.
inline bool sound(const Stand& s)
{
    return loop::live(s.at) && std::isfinite(s.at.x) && std::isfinite(s.at.y) && std::isfinite(s.at.z)
        && std::isfinite(s.yaw);
}

inline bool within(const Stand& now, const Stand& wanted, float distance, float angle)
{
    const float z = now.at.z - wanted.at.z;
    return apart(now.at, wanted.at) <= distance * distance && z * z <= height * height
        && stream::turn(now.yaw, wanted.yaw) <= angle;
}

class Track {
    Grant grant {};
    Frame last {};
    unsigned long long fresh = 0;
    unsigned missed = 0;
    bool open = false, together = false;

    Step end(Verdict why)
    {
        open = together = false;
        return { why, false, false };
    }
    Step hold(Verdict why)
    {
        together = false;
        return { why, false, false };
    }
public:
    bool following() const { return open && together; }
    // The place of both actors is the authority's until the grant ends, also during a pause.
    bool leads() const { return open && last.tick; }
    const Frame& wanted() const { return last; }

    Verdict join(const Grant& g, Local current)
    {
        if (!current.session || !current.epoch || !current.source || !current.target || !(g.binding == current)
            || !g.world.valid() || g.world.session != current.session)
            return Verdict::unbound;
        *this = {};
        grant = g;
        open = true;
        return Verdict::moving;
    }

    // Once per presentation frame with fresh readings. Everything but a pause ends the grant.
    Step step(const Frame& f, Local current, unsigned long long now, const Stand& player, const Stand& target)
    {
        if (!open)
            return { Verdict::none, false, false };
        if (!(grant.binding == current))
            return end(Verdict::unbound);
        const bool added = stream::whole(f) && f.tick > last.tick;
        if (added && !f.world.valid())
            return hold(Verdict::paused);
        if (added && !(f.world == grant.world))
            return end(Verdict::unbound);
        // The readings answer the frame before this one.
        if (last.tick) {
            together = within(player, last.player, close, aligned) && within(target, last.target, close, aligned);
            missed = together ? 0 : missed + 1;
            if (missed >= patience)
                return end(Verdict::lost);
        }
        if (added) {
            if (!sound(f.player) || !sound(f.target))
                return end(Verdict::outside);
            last = f;
            fresh = now;
        }
        if (!last.tick)
            return { Verdict::moving, false, false };
        if (now - fresh > silence)
            return hold(Verdict::stale);
        // The heading may be anywhere, only the way is limited.
        if (!within(player, last.player, farthest, 4) || !within(target, last.target, farthest, 4))
            return end(Verdict::distant);
        return { together ? Verdict::there : Verdict::moving, !within(player, last.player, still, straight),
            !within(target, last.target, still, straight) };
    }
};
} // namespace altar::place
