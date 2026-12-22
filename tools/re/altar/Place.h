#pragma once
#include "RoundTrip.h"

// Positions come from Viblivion. The presentation follows between swings and confirms before the next one.
namespace altar::place
{
using loop::Local;
using loop::Pose;
using loop::Word;

constexpr float arrived = 1; // Horizontal distance that needs no move and counts as there.
constexpr float farthest = 160; // One correction. A longer way is a different scene, not a correction.
constexpr float height = 12; // The two builds return different ground heights in this room.
constexpr unsigned patience = 20; // Samples until a move that did not happen is given up.

struct Order {
    Local binding;
    loop::World world;
    Word tick;
    Pose player, target;
};
static_assert(sizeof(Order) == 80, "Private placement layout");

enum class Verdict : Word { none, unbound, swinging, stale, outside, distant, moving, there, lost };

inline float apart(Pose a, Pose b)
{
    const float x = a.x - b.x, y = a.y - b.y;
    return x * x + y * y;
}

inline bool inside(Pose p)
{
    return loop::live(p) && p.x >= 170 && p.x <= 510 && p.y >= 340 && p.y <= 640 && p.z >= -210 && p.z <= -100;
}

inline bool near(Pose from, Pose to)
{
    const float z = from.z - to.z;
    return apart(from, to) <= farthest * farthest && z * z <= height * height;
}

inline bool there(Pose now, Pose wanted)
{
    const float z = now.z - wanted.z;
    return apart(now, wanted) <= arrived * arrived && z * z <= height * height;
}

class Follow {
    Order wanted {};
    Local binding {};
    Word newest = 0;
    unsigned left = 0;
    bool open = false;
public:
    // A new swing waits until the last order was carried out. No order yet also means yes.
    bool settled() const { return !open; }

    Verdict take(const Order& o, Local current, bool swinging, Pose player, Pose target)
    {
        if (!current.epoch || !current.source || !current.target || !(o.binding == current) || !o.world.valid()
            || o.world.session != current.session)
            return Verdict::unbound;
        if (swinging)
            return Verdict::swinging;
        if (o.tick <= newest)
            return Verdict::stale;
        if (!inside(o.player) || !inside(o.target))
            return Verdict::outside;
        if (!near(player, o.player) || !near(target, o.target))
            return Verdict::distant;
        newest = o.tick;
        wanted = o;
        binding = current;
        left = patience;
        open = true;
        return Verdict::moving;
    }

    bool movesPlayer(Pose now) const { return open && !there(now, wanted.player); }
    bool movesTarget(Pose now) const { return open && !there(now, wanted.target); }

    // Once per sample with fresh readings. A lost order stays unsettled until a new one arrives.
    Verdict observe(Local current, Pose player, Pose target)
    {
        if (!open)
            return Verdict::none;
        if (!(binding == current)) {
            open = false; // The swing gate has its own binding. Nothing of this order survives it.
            left = 0;
            return Verdict::unbound;
        }
        if (!left)
            return Verdict::none;
        if (there(player, wanted.player) && there(target, wanted.target)) {
            open = false;
            left = 0;
            return Verdict::there;
        }
        return --left ? Verdict::moving : Verdict::lost;
    }
};
} // namespace altar::place
