#pragma once
#include <cstdint>

// The private graphics pipeline and fragment library both include the
// alpha-test byte. Reserve a bit only inside these in-memory keys. Keep
// the specialization value and the persisted manifest independent of it.
namespace wave {
constexpr std::uint8_t bit = 128;
constexpr bool active(std::uint8_t key) { return (key & bit) != 0; }
constexpr std::uint8_t alpha(std::uint8_t key) { return key & ~bit; }
constexpr std::uint8_t key(std::uint8_t alphaTest, bool eligible, bool original, unsigned samples) {
    return eligible && !original && samples <= 1 ? alphaTest | bit : alphaTest;
}
} // namespace wave
