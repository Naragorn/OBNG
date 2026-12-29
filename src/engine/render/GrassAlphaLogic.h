#pragma once

#include <cstdint>

namespace obng::engine::render::grass_alpha {

using Word = std::uint32_t;
constexpr Word kOriginal = 163;
constexpr Word kPatched = 164;
constexpr Word kFingerprint = 0xf0aa0186u;

// Only the caller's validated GRASS2004.pso may be rearranged. Keep the
// original operands, interpolants, UVs and implicit sampler derivatives.
// The new CMP writes -1 or +1 to all lanes using the existing c0.xy.
// TEXKILL consumes that sign before the two remaining texture reads.
template<class T>
constexpr Word Transform(const T (&in)[kOriginal], T (&out)[kPatched]) {
    static_assert(sizeof(T) == sizeof(Word));
    Word at = 0;
    const auto copy = [&](Word first, Word end) {
        for (Word i = first; i < end; ++i) out[at++] = in[i];
    };
    copy(0, 99);      // declarations
    copy(107, 111);   // diffuse fetch
    copy(137, 141);   // original cutoff difference into r0.w
    out[at++] = 0x04000058u; // cmp r3, r0.w, c0.x, c0.y
    out[at++] = 0x800f0003u;
    out[at++] = 0x80ff0000u;
    out[at++] = 0xa0000000u;
    out[at++] = 0xa0550000u;
    out[at++] = 0x01000041u; // texkill r3
    out[at++] = 0x800f0003u;
    copy(99, 107);    // shadows
    copy(111, 137);
    copy(141, 145);
    copy(150, 155);
    out[at++] = 0x02000001u; // mov r0.w, t5.w (the multiplier was one)
    out[at++] = in[156];
    out[at++] = in[158];
    copy(159, 163);
    return at;
}

template<class T>
inline bool Build(const T (&in)[kOriginal], T (&out)[kPatched]) {
    Word hash = 2166136261u;
    for (auto v : in) {
        for (Word i = 0; i < 32; i += 8)
            hash = (hash ^ ((v >> i) & 255u)) * 16777619u;
    }
    return hash == kFingerprint && Transform(in, out) == kPatched;
}
}  // namespace obng::engine::render::grass_alpha
