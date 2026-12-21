#pragma once
#include <cmath>
#include <cstdint>

namespace altar
{
constexpr std::uint32_t kNpc = 0x0001fc43;
constexpr std::uint32_t kBase = 0x00025200;

struct Reading {
    std::uint32_t id, base, actorCell, playerCell;
    float x, y, z;
    bool backlink, host, active, pending, disabled;
};

enum class State { wrongActor, invalid, disabled, outside, unpaired, pending, linked };

inline State classify(const Reading& r)
{
    if (r.id != kNpc || r.base != kBase)
        return State::wrongActor;
    if (!std::isfinite(r.x) || !std::isfinite(r.y) || !std::isfinite(r.z))
        return State::invalid;
    if (r.disabled)
        return State::disabled;
    if (!r.actorCell || r.actorCell != r.playerCell)
        return State::outside;
    if (!r.backlink || !r.host || !r.active)
        return State::unpaired;
    return r.pending ? State::pending : State::linked;
}
} // namespace altar
