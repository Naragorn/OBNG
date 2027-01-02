#pragma once

// The two dynamic descriptor sets point at the original ring slices. Keep
// constants in the same precision and layout, including relative addressing.
// Select values, never opaque descriptors or the results of texture samples.
#include <cctype>
#include <cstdint>
#include <string>

namespace stereo_shader {
// The translator emits literal register subscripts unless addressing is
// relative. Unknown expressions and large register files need a full compare.
inline uint64_t pixelInputs(const std::string& glsl) {
    uint64_t mask = 0;
    std::size_t p = 0;
    while ((p = glsl.find("psc",p)) != glsl.npos) {
        p += 3;
        if (glsl[p] == ';') continue;
        if (glsl.compare(p,2,".c")) return UINT64_MAX;
        p += 2;
        if (glsl[p++] != '[' || glsl[p] < '0' || glsl[p] > '9') return UINT64_MAX;
        unsigned index = 0;
        do {
            index = index*10 + unsigned(glsl[p++]-'0');
            if (index >= 64) return UINT64_MAX;
        } while (glsl[p] >= '0' && glsl[p] <= '9');
        if (glsl[p] != ']') return UINT64_MAX;
        mask |= uint64_t(1) << index;
    }
    return mask;
}

inline bool identifier(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

inline bool selectReads(std::string& glsl, const std::string& name) {
    const auto token = name + ".";
    std::size_t pos = 0;
    while ((pos = glsl.find(token, pos)) != glsl.npos) {
        const auto start = pos;
        pos += token.size();
        if (start && identifier(glsl[start-1])) continue;
        if (pos == glsl.size() || !identifier(glsl[pos])) return false;
        while (pos < glsl.size() && identifier(glsl[pos])) ++pos;
        if (glsl[pos] == '[') {
            unsigned depth = 1;
            while (++pos < glsl.size()) {
                if (glsl[pos] == '[') ++depth;
                if (glsl[pos] == ']' && !--depth) break;
            }
            if (depth || pos == glsl.size()) return false;
            ++pos;
        }
        const auto field = glsl.substr(start, pos-start);
        if (field.find(token, token.size()) != field.npos) return false;
        const auto expression = "(gl_ViewIndex == 0 ? " + field + " : mv_" + field + ")";
        glsl.replace(start, pos-start, expression);
        pos = start + expression.size();
    }
    return true;
}

inline bool duplicate(std::string& glsl, unsigned index, const std::string& block, const std::string& instance) {
    const std::string binding = "layout(set = 1, binding = " + std::to_string(index);
    const auto start = glsl.find(binding);
    if (start == glsl.npos) return glsl.find(instance+".") == glsl.npos;
    const auto header = binding + ", std140) uniform " + block + " {";
    const auto tail = "} " + instance + ";";
    const auto end = glsl.find(tail, start);
    if (glsl.compare(start,header.size(),header) || end == glsl.npos ||
        glsl.find(binding,start+1) != glsl.npos) return false;
    auto copy = glsl.substr(start,end+tail.size()-start);
    copy.replace(copy.find("set = 1"),7,"set = 2");
    copy.insert(copy.find(block),"mv_");
    copy.insert(copy.size()-instance.size()-1,"mv_");
    glsl.insert(end+tail.size(),"\n"+copy);
    return selectReads(glsl,instance);
}

inline std::string variant(std::string source) {
    const std::string version = "#version 450\n";
    const std::string main = "void main() {\n";
    if (source.compare(0,version.size(),version) || source.find(main) == source.npos ||
        source.find("gl_ViewIndex") != source.npos || source.find("set = 2") != source.npos ||
        source.find("push_constant") != source.npos) return {};
    if (!duplicate(source,0,"VSConsts","vsc") || !duplicate(source,1,"PSConsts","psc") ||
        !duplicate(source,2,"D3DRenderState","rs") || !duplicate(source,3,"FFState","ff")) return {};
    source.insert(version.size(),"#extension GL_EXT_multiview : require\n");
    {
        // Unmatched objects still execute in their original order, in exactly
        // the eye which saw them. Never rewrite the original clip position.
        const auto pos = source.find(main);
        const auto end = source.rfind('}');
        if (end == source.npos || end < pos || source.find("return;",pos) != source.npos) return {};
        source.insert(end,"    gl_CullDistance[0] = (mv_views & (1u << gl_ViewIndex)) != 0u ? 1.0 : -1.0;\n");
        source.insert(pos,"out float gl_CullDistance[1];\n"
                          "layout(push_constant) uniform MvVisibility { uint mv_views; };\n");
    }
    return source;
}
} // namespace stereo_shader
