#pragma once
#include "VegetationLogic.h"

// Class A, private single-sample trial. The same alpha comparison runs after
// the last texture fetch. Write coverage instead of killing the invocation.
// No shader changes outside the six original translation fingerprints.
namespace vegetation {
inline std::string sampleCoverage(const std::string& glsl) {
    if (identify(glsl)==Kind::Other) return {};
    constexpr char header[] = "void d3d_alpha_test(float a) {\n";
    constexpr char kill[] = "if (!pass) discard;";
    const auto at=glsl.find(header);
    const auto end=glsl.find(kill);
    if (at==glsl.npos || end==glsl.npos || at>=end || glsl.find("gl_SampleMask")!=glsl.npos ||
        glsl.find("d3d_alpha_test(oC0.a);",end)==glsl.npos || glsl.find("discard;",end+sizeof(kill))!=glsl.npos)
        return {};
    auto result=glsl;
    result.replace(end,sizeof(kill)-1,"gl_SampleMask[0] = pass ? -1 : 0;");
    // The disabled and ALWAYS branches return before computing 'pass'.
    result.insert(at+sizeof(header)-1,"    gl_SampleMask[0] = -1;\n");
    return result;
}
} // namespace vegetation
