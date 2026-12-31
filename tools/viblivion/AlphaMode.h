#pragma once
#include <cstdint>

namespace benchalpha {
// Specialization constant 0 was a boolean. Keep 0 = off and 1 = dynamic.
// Only split the two common comparisons. Never key on the varying threshold.
constexpr std::uint8_t mode(bool specialize, bool enabled, std::uint32_t function) {
    if (!enabled || function == 8) return 0;
    if (specialize && (function == 5 || function == 7)) return static_cast<std::uint8_t>(function);
    return 1;
}

bool enabled();
bool proof();

// Only the worker changes this, in queue order around a diagnostic replay.
inline bool& generic() {
    static thread_local bool value = false;
    return value;
}

inline std::uint8_t key(bool test, std::uint32_t function) {
    static const bool specialize = enabled();
    return mode(specialize && !generic(), test, function);
}
} // namespace benchalpha
