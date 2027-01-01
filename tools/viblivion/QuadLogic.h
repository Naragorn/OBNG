#pragma once
#include "FogLogic.h"

namespace grassquad {
constexpr bool enabled(bool requested, bool supported, vegetation::Kind kind) {
    return requested && supported && kind == vegetation::Kind::Grass;
}

// A quad with any surviving covered invocation must run the full shading
// path on all four lanes. Keep helper lanes for the implicit-LOD fetches.
inline std::string specialize(const std::string& glsl) {
    using benchfog::substitute;
    auto code = vegetation::early(glsl, vegetation::Kind::Grass);
    if (code.empty()) return {};
    const char* declarations =
        "#extension GL_EXT_shader_quad_control : require\n"
        "#extension GL_KHR_shader_subgroup_quad : require\n"
        "#extension GL_KHR_shader_subgroup_vote : require\n"
        "layout(quad_derivatives) in;\n"
        "layout(full_quads) in;\n";
    if (!substitute(code, "#extension GL_EXT_demote_to_helper_invocation : require\n", declarations) ||
        !substitute(code, "void d3d_alpha_test(float a) {", "bool benchKeep(float a) {") ||
        !substitute(code, "if (d3d_alpha_on == 0) return;", "if (d3d_alpha_on == 0) return true;") ||
        !substitute(code, "if (func == 8) return;", "if (func == 8) return true;") ||
        !substitute(code, "if (!pass) demote;", "return pass;")) return {};
    const auto test = code.find("    d3d_alpha_test(r0.w);");
    if (test == code.npos) return {};
    const auto end = code.find("\n}", test);
    if (end == code.npos || end >= code.find("void main()")) return {};
    code.insert(end, "\n    }\n    if (!benchKeepLane) discard;");
    if (!substitute(code, "    d3d_alpha_test(r0.w);",
                    "    bool benchKeepLane = benchKeep(r0.w);\n"
                    "    if (subgroupQuadAny(benchKeepLane && !gl_HelperInvocation)) {")) return {};
    return code;
}
} // namespace grassquad
