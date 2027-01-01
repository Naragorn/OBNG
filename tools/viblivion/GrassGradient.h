#pragma once
#include "VegetationLogic.h"

// Class C trial, zero tolerated byte differences. Keep derivatives in
// uniform flow, before the alpha discard. No implicit LOD after it.
namespace grassgrad {
inline bool replace(std::string& code, const std::string& old, const std::string& value) {
    const auto at=code.find(old);
    if (at==code.npos || code.find(old,at+old.size())!=code.npos) return false;
    code.replace(at,old.size(),value);
    return true;
}

inline std::string build(const std::string& source, unsigned mode) {
    using namespace vegetation;
    if ((mode!=1 && mode!=2) || source.size()!=3128 || identify(source)!=Kind::Grass) return {};
    auto code=early(source,Kind::Grass);
    const std::string rate=mode==1 ? "Fine" : "Coarse";
    std::string derivatives;
    if (!replace(code,"#extension GL_EXT_demote_to_helper_invocation : require\n","") ||
        !replace(code,"if (!pass) demote;","if (!pass) discard;")) return {};
    for (unsigned i=1;i<=2;++i) {
        const auto uv="t"+std::to_string(i+1)+".xy";
        const auto n=std::to_string(i);
        derivatives+="    vec2 dx"+n+" = dFdx"+rate+"("+uv+");\n";
        derivatives+="    vec2 dy"+n+" = dFdy"+rate+"("+uv+");\n";
        if (!replace(code,"texture(s"+n+", "+uv+")",
                    "textureGrad(s"+n+", "+uv+", dx"+n+", dy"+n+")")) return {};
    }
    const std::string kill="    d3d_alpha_test(r0.w);";
    if (!replace(code,kill,derivatives+kill)) return {};
    return code;
}
} // namespace grassgrad
