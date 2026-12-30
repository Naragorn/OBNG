#pragma once

#include <bit>
#include <cstdint>
#include <cstring>

#include "SceneUpdateLogic.h"

namespace obng::engine::scene::attach_world {
namespace scene = scene_update;
using scene::Handle;
using scene::Kind;
using scene::Transform;
using Word = std::uint32_t;
inline constexpr Word kDepthLimit = 40;

struct Totals {
    Word composed{}, collisions{}, fallback{}, other{}, mismatches{};
};

// Never change the floating point environment of a game callback.
// x87 precision control must be single. Exception masks must be set.
inline bool Supported(Word x87, Word sse) {
    return (x87 & 0x33fu) == 0x3fu && (sse & 0x1f80u) == 0x1f80u;
}

inline Word Rounding(Word x87, Word sse) {
    return (sse & ~0x6000u) | ((x87 & 0xc00u) << 3);
}

// Compose has at most three products in a term. Restrict the inputs to
// zero or magnitudes [2^-32, 2^32]. Products and sums stay finite, and
// even cancellation cannot produce a subnormal intermediate. The first
// products are multiples of 2^-87 and the scaled sum of 2^-119.
inline bool Safe(const Transform& t) {
    struct Words { Word v[13]; };
    static_assert(sizeof(Words) == sizeof(t));
    const auto bits = std::bit_cast<Words>(t);
    Word bad = 0;
    for (auto v : bits.v) {
        const auto magnitude = v & 0x7fffffffu;
        bad |= Word(magnitude != 0) & Word(magnitude - 0x2f800000u > 0x20000000u);
    }
    return bad == 0;
}

inline bool Nonzero(float radius) {
    // x87 compares signed zeros equal, but accepts subnormals even with
    // DAZ set in MXCSR. Unordered is also a contribution at 0x0070A139.
    return (std::bit_cast<Word>(radius) & 0x7fffffffu) != 0;
}

// Execute every side effect once. The native world call includes a
// collision callback when present. Comparison only duplicates pure math.
template<bool Compare, class Port>
inline void World(Port& p, Handle h, Totals& stats) {
    if (p.Collision(h)) {
        ++stats.collisions;
        p.NativeWorld(h);
        return;
    }
    Transform world;
    if (!p.ComposeWorld(h, world)) {
        ++stats.fallback;
        p.NativeWorld(h);
        return;
    }
    ++stats.composed;
    if constexpr (Compare) {
        p.NativeWorld(h);
        const auto actual = p.ReadWorld(h);
        if (std::memcmp(&actual, &world, sizeof(world))) ++stats.mismatches;
    } else {
        p.WriteWorld(h, world);
    }
}

// Only controller-free Update(0, false). Unlike the flat actor order,
// read live child slots after each call. A collision, an overridden child
// or a geometry bound can mutate the tree. Never replay a callback.
template<bool Compare, class Port>
void Down(Port& p, Handle h, Word depth, Totals& stats) {
    const auto kind = depth < kDepthLimit ? p.KindOf(h) : Kind::Other;
    if (kind == Kind::Other) {
        ++stats.other;
        p.UpdateDownwardOriginal(h, 0.0f, false);
        return;
    }
    World<Compare>(p, h, stats);
    if (kind != Kind::Node) {
        p.UpdateWorldBound(h);
        return;
    }
    p.SetBoundRadius(h, 0.0f);
    for (Word i = 0; i < p.SlotCount(h); ++i) {
        const auto child = p.ChildAt(h, i);
        if (!child) continue;
        Down<Compare>(p, child, depth + 1, stats);
        if (!Nonzero(p.BoundRadius(child))) continue;
        if (Nonzero(p.BoundRadius(h))) p.MergeBound(h, child);
        else p.CopyBound(h, child);
    }
}
}  // namespace obng::engine::scene::attach_world
