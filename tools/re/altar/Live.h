#pragma once
#include <cstdint>

namespace altar
{
struct Request {
    std::uint32_t run, sequence, op;
    float x, y, z;
};
static_assert(sizeof(Request) == 24);

struct Gate {
    bool valid, owns, same;
    unsigned mode, first, next;
};

enum class Action { reject, freeze, send, release, idle };

constexpr bool canRelease(const Gate& g)
{
    return g.owns && g.first == 4 && !g.next;
}

constexpr Action decide(const Gate& g, const Request& r, unsigned run, unsigned sequence)
{
    if (!run || run != r.run || r.sequence != sequence)
        return Action::reject;
    if (r.op == 3 && canRelease(g))
        return Action::release;
    if (!g.valid)
        return Action::reject;
    if (r.op == 1 && !g.owns && g.mode == 1 && !g.first && !g.next)
        return Action::freeze;
    if (r.op == 2 && g.same && g.mode == 2 && canRelease(g) && r.x >= 170 && r.x <= 510 && r.y >= 340
        && r.y <= 560 && r.z >= -210 && r.z <= -100)
        return Action::send;
    return Action::reject;
}
} // namespace altar
