#pragma once
#include "Stream.h"
#include <atomic>
#include <cstdint>

// The game builds its walk from the movement component's velocity. A led pawn gets the authority's.
namespace altar::gait
{
using stream::Pace;

constexpr double unit = 1.42875; // UE centimetres in one TES unit.
constexpr float fastest = 2000; // TES units per second. More is no movement of an actor.
constexpr unsigned long long memory = 250; // Milliseconds a pace holds without being sent again.

struct Vector { double x, y, z; };

// North is plus Y in TES and minus Y in UE.
inline Vector velocity(Pace p) { return { p.east * unit, p.north ? -p.north * unit : 0, 0 }; }

// Counts as move input. The pawn's tick checks both axes one after the other and the last one decides,
// so a walk straight along one axis needs a little of the other.
inline Vector request(Pace p)
{
    const auto apart = [](double v) { return std::fabs(v) >= 1 ? v : v < 0 ? -1.0 : 1.0; };
    const auto v = velocity(p);
    return { apart(v.x), apart(v.y), 0 };
}

struct Move { bool valid; Pace pace; };

// Written on the TES thread, read on the UE game thread. One value each, a mixture of two paces is harmless.
class Stride {
    std::atomic<std::uintptr_t> component { 0 };
    std::atomic<float> east { 0 }, north { 0 };
    std::atomic<unsigned long long> sent { 0 };
public:
    void lead(std::uintptr_t movement, Pace p, unsigned long long now)
    {
        const bool sound = std::fabs(p.east) <= fastest && std::fabs(p.north) <= fastest;
        east = sound ? p.east : 0;
        north = sound ? p.north : 0;
        sent = now;
        component = movement;
    }
    void release() { component = 0; }
    bool leads(std::uintptr_t movement) const { return movement && movement == component; }
    Move moves(std::uintptr_t movement, unsigned long long now) const
    {
        const Pace p { east, north };
        const auto at = sent.load();
        return { leads(movement) && (now <= at || now - at <= memory) && !p.still(), p };
    }
};
} // namespace altar::gait
