#pragma once
#include "GrassGradient.h"

namespace shadowlod {
// A level-zero lookup is only a candidate for the one-level canopy mask.
// Numeric values are D3D9 LINEAR=2, NONE=0 and VK_FORMAT_B8G8R8A8_UNORM=44.
struct Binding {
    unsigned width, height, format, levels, samples;
    unsigned min, mag, mip, first, bias, forced;
};

constexpr bool supported(Binding s) {
    return s.width==256 && s.height==256 && s.format==44 && s.levels==1 && s.samples==1 &&
           s.min==2 && s.mag==2 && !s.mip && !s.first && !s.bias && s.forced<=1;
}

inline std::string build(const std::string& glsl) {
    using namespace vegetation;
    if (glsl.size()!=3128 || identify(glsl)!=Kind::Grass) return {};
    auto code=early(glsl,Kind::Grass);
    const std::string multi="    r2 = texture(s1, t2.xy);\n";
    const std::string kill="    d3d_alpha_test(r0.w);\n";
    if (!grassgrad::replace(code,"#extension GL_EXT_demote_to_helper_invocation : require\n","") ||
        !grassgrad::replace(code,"if (!pass) demote;","if (!pass) discard;") ||
        !grassgrad::replace(code,multi,"") || !grassgrad::replace(code,kill,multi+kill) ||
        !grassgrad::replace(code,"texture(s2, t3.xy)","textureLod(s2, t3.xy, 0.0)")) return {};
    return code;
}
} // namespace shadowlod
