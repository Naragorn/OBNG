#pragma once
#include <cstdint>

// Class B. Keep a pending load-op clear attached to its original target
// when only unrelated sampled resources change layout before the draw.
namespace foldclear {
struct State {
    std::uint32_t colours;
    bool depth,stencil,rendering,query;
};

constexpr bool pending(State s) {
    return (s.colours || s.depth || s.stencil) && !s.rendering && !s.query;
}

// Require ordinary, separately allocated images. Unknown external storage
// stays on the unmodified path, as does a second view of the same memory.
template<class Image,class Allocation>
constexpr bool separate(Image a,Allocation left,Image b,Allocation right) {
    return a && b && left && right && a!=b && left!=right;
}

constexpr bool active(std::uint64_t frame, unsigned phase) {
    if (!phase) return frame!=0;
    const auto slot=(frame-1u)&3u;
    return frame && phase<=2 && ((slot==1 || slot==2)==(phase==1));
}
} // namespace foldclear
