#pragma once
#include "VegetationLogic.h"
#include "TileLogic.h"

// Class B. Restrict both paths to the existing conservative opacity proof.
// All color draws still execute with the original fragment module.
namespace grassdepth {
bool enabled();
bool equal();
bool nearOnly();

struct State {
    bool indexed, module, single, lessEqual, writes, bias, stencil, query, stereo, rgb;
};
constexpr bool supported(State s) {
    return s.indexed && s.module && s.single && s.lessEqual && s.writes &&
           !s.bias && !s.stencil && !s.query && !s.stereo && s.rgb;
}

inline std::string build(const std::string& glsl, bool exact=false) {
    if (glsl.size()!=3128 || vegetation::identify(glsl)!=vegetation::Kind::Grass) return {};
    // Copy only the diffuse fetch and the three original alpha operations
    // from the fingerprinted translation. Keep centroid and LOD qualifiers.
    const auto body = glsl.find("void shader_main() {");
    if (body==glsl.npos) return {};
    auto code = glsl.substr(0,body);
    code += "void main() {\n";
    for (auto prefix : {"    r0 = texture(s0,", "    r0.w = -r0.w", "    r0.w = (", "    r0.w = r0.w *"}) {
        const auto start = glsl.find(prefix,body);
        const auto end = glsl.find('\n',start);
        if (start==glsl.npos || end==glsl.npos || glsl.find(prefix,start+1)!=glsl.npos) return {};
        code.append(glsl,start,end+1-start);
    }
    if (!exact) code += "    if (r0.w != 1.0) discard;\n";
    code += "    d3d_alpha_test(r0.w);\n    oC0 = vec4(0.0);\n}\n";
    return code;
}
} // namespace grassdepth
