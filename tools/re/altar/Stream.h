#pragma once
#include "RoundTrip.h"
#include <cmath>
#include <cstddef>

// One frame per update from Viblivion: where its pair stands and which way it looks.
namespace altar { namespace stream {
using loop::Pose;
using loop::Word;
using loop::World;

struct Pace { // Units per second.
    float east, north;
    bool still() const { return east == 0 && north == 0; }
};
struct Stand {
    Pose at;
    float yaw; // Radians, clockwise from north, as both engines store it.
    Pace pace {};
};
struct Act { Word serial, group, drawn; }; // The target's latest attack, see Swing.h.
// The player's health bar from 0 to 1, how many blows cost health and what the latest one cost. See Harm.h.
struct Harm { float part; Word hits; float loss; };
// Blows that ended on a guard, the part the latest lost there, what it still cost, and whether the attacker
// recoiled. See Guard.h.
struct Parry { Word hits; float part, loss; Word recoil; };
struct Guard { Word up; Parry player, target; };
struct Frame { World world; Word tick; Stand player, target; Act act; Harm harm; Guard guard; Word check; };
static_assert(sizeof(Frame) == 152, "Private stream layout");

inline Word hash(const void* data, std::size_t size)
{
    const auto* bytes = static_cast<const unsigned char*>(data);
    Word sum = 2166136261u;
    for (std::size_t i = 0; i < size; ++i) sum = (sum ^ bytes[i]) * 16777619u;
    return sum;
}
inline Word sum(const Frame& f) { return hash(&f, offsetof(Frame, check)); }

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
    struct Entry { Word tick; Pose player, target; unsigned long long ms; } entries[32] {};
public:
    // Over several updates, one alone is as uneven as the frame times.
    static constexpr unsigned long long window = 130, shortest = 20; // Milliseconds.
    static constexpr float slowest = 30, fastest = 1000; // Units per second. Below it is shoved, above it jumped.
    static constexpr Word reach = 30; // Updates, two thirds of a second at 45 per second.
    void clear() { for (auto& e : entries) e = {}; latest = 0; }
    void add(Word tick, Pose player, Pose target, unsigned long long ms = 0) {
        entries[tick % 32] = { tick, player, target, ms };
        latest = tick;
    }
    Pace pace(bool player) const {
        const auto& now = entries[latest % 32];
        const Entry* from = nullptr;
        for (const auto& e : entries)
            if (e.tick && e.tick < now.tick && now.ms - e.ms <= window && (!from || e.tick < from->tick)) from = &e;
        if (!from || now.ms - from->ms < shortest) return {};
        const auto a = player ? from->player : from->target, b = player ? now.player : now.target;
        const float x = b.x - a.x, y = b.y - a.y, s = static_cast<float>(now.ms - from->ms) / 1000;
        const float speed = std::sqrt(x * x + y * y) / s;
        return speed >= slowest && speed <= fastest ? Pace { x / s, y / s } : Pace {};
    }
    bool saw(Word now, Pose from, Pose to) const {
        for (const auto& e : entries)
            if (e.tick && e.tick <= now && now - e.tick <= reach && loop::matches(e.player, e.target, from, to))
                return true;
        return false;
    }
private:
    Word latest = 0;
};
} }
