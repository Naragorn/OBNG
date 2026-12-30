#pragma once

#include <cstdint>

namespace obng::engine::scene::property_array {
using Word = std::uint32_t;

// Ten property handles, starting at +8 in the 48-byte state. This is
// the array alone. Object header, lifetime and refcounts stay native.
struct Slots {
    Word handles[10]{};
};
static_assert(sizeof(Slots) == 40);

inline bool Shape(Word stride, Word count) {
    return stride == sizeof(Word) && count == 10;
}

inline bool Empty(const Slots& slots) {
    Word any = 0;
    for (auto h : slots.handles) any |= h;
    return !any;
}

enum class Result { Original, Routed, Match, Mismatch };

// Eligibility includes the call arguments and the original element
// routines. In compare mode run the original exactly once. No reference
// operations are ever duplicated, including on a failed check.
template<bool Initialize, class Port>
inline Result Apply(Port& p, bool eligible, bool compare) {
    if (!eligible || (!Initialize && !Empty(p.Read()))) {
        p.Original();
        return Result::Original;
    }
    if (compare) {
        p.Original();
        return Empty(p.Read()) ? Result::Match : Result::Mismatch;
    }
    if constexpr (Initialize) p.Write(Slots{});
    return Result::Routed;
}
}  // namespace obng::engine::scene::property_array
