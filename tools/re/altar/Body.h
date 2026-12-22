#pragma once
#include <cmath>
#include <cstdint>

// What one paired actor stands on. Field offsets in knowledge/altar-cell.md.
namespace altar::body
{
enum Mode : unsigned char { none, walking, navigating, falling, swimming, flying, custom };
constexpr double unitScale = 1.42875; // UE units for one TES unit, Y mirrored.

struct Body {
    std::uintptr_t ref = 0, entry = 0, pawn = 0, movement = 0, base = 0;
    std::uint32_t cell = 0;
    unsigned char mode = 0, floor = 0; // Floor bit 0 blocking, bit 1 walkable.
    float distance = 0, timer = 0;
    float at[3] {};
    double root[3] {}, speed = 0;
    bool active = false, processing = false;
};

// fetch(address, destination, size) must fail on an unreadable range.
template <class T, class Fetch> bool get(const Fetch& fetch, std::uintptr_t p, unsigned offset, T& out)
{
    return p && fetch(p + offset, &out, sizeof(out));
}

// The engine writes these fields while we read. One row is not an atomic snapshot.
template <class Fetch> Body observe(std::uintptr_t ref, const Fetch& fetch)
{
    Body b;
    std::uintptr_t place = 0, back = 0, root = 0, owner = 0;
    unsigned char kind = 0, state = 0, disabled = 1;
    if (!get(fetch, ref, 0x48, b.entry) || !get(fetch, ref, 0x80, place) || !get(fetch, ref, 0x64, b.at)
        || !get(fetch, ref, 0xe0, disabled))
        return b;
    b.ref = ref;
    if (get(fetch, place, 8, kind) && kind == 0x30)
        get(fetch, place, 0x10, b.cell);
    if (!get(fetch, b.entry, 0, back) || back != ref || !get(fetch, b.entry, 0x10, state)
        || !get(fetch, b.entry, 8, b.pawn))
        return b;
    if (!get(fetch, b.pawn, 0x770, b.movement) || !get(fetch, b.movement, 0x180, owner) || owner != b.pawn
        || !get(fetch, b.movement, 0x221, b.mode) || !get(fetch, b.movement, 0x428, b.floor)
        || !get(fetch, b.movement, 0x42c, b.distance) || !get(fetch, b.movement, 0x11a4, b.timer)
        || !get(fetch, b.movement, 0xe0, b.speed) || !get(fetch, b.pawn, 0x340, b.base)
        || !get(fetch, b.pawn, 0x1a0, root) || !get(fetch, root, 0x280, b.root)) {
        b.movement = 0;
        return b;
    }
    b.active = state == 1 && !disabled;
    return b;
}

// A walkable contact that this component reports now, not an assumption from the cell ID.
inline bool supported(const Body& b)
{
    return b.active && b.movement && (b.mode == walking || b.mode == navigating) && (b.floor & 3) == 3
        && b.base && std::isfinite(b.distance) && b.distance >= -12 && b.distance <= 8 && b.timer == 0
        && std::isfinite(b.speed) && std::fabs(b.speed) < 20;
}

// The two engines must also agree on the place. The root is the middle of the capsule.
inline bool agrees(const Body& b)
{
    const double x = b.root[0] - b.at[0] * unitScale, y = b.root[1] + b.at[1] * unitScale,
                 z = b.root[2] - b.at[2] * unitScale;
    return std::fabs(x) <= 12 && std::fabs(y) <= 12 && z >= 40 && z <= 160;
}
} // namespace altar::body
