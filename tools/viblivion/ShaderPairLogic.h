#pragma once
#include <cstdint>

// Diagnostic comparison only. Positions 1 and 4 use the original in phase
// one, the candidate in phase two. Both eyes use the same presentation ID.
namespace shaderpair {
constexpr bool reference(std::uint64_t frame, unsigned phase) {
    const unsigned slot = unsigned((frame-1) & 3);
    return phase && ((slot == 0 || slot == 3) == (phase == 1));
}

struct Work {
    std::uint64_t signature{}, elements{};
    std::uint32_t draws{}, originals{}, specialized{}, reserved{};

    void append(std::uint64_t shader, std::uint32_t count, std::uint32_t states,
                bool original, bool specializedKey) {
        // Order-sensitive signature. The input describes the draw shape,
        // not every vertex, texture byte, animation phase or camera matrix.
        constexpr std::uint64_t prime = 1099511628211ULL;
        signature = ((signature ^ shader)*prime ^ (std::uint64_t(states)<<32 | count))*prime;
        elements += count;
        ++draws;
        originals += original;
        specialized += specializedKey;
    }
};
static_assert(sizeof(Work) == 32);

constexpr std::uint32_t state(bool blend, bool alpha, unsigned function, unsigned ref,
                              bool fog, unsigned table, bool indexed) {
    return unsigned(blend) | unsigned(alpha)<<1 | (function&15)<<2 | (ref&255)<<6 |
           unsigned(fog)<<14 | (table&255)<<15 | unsigned(indexed)<<23;
}
} // namespace shaderpair
