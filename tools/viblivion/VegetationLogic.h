#pragma once
#include <cstdint>
#include <string>
#include <string_view>

// Private translator output only. Identify the whole generated program,
// including helper bodies, before moving any instructions. No per-draw parsing.
namespace vegetation {
enum class Kind { Other, Grass, Leaf };
inline Kind identify(std::string_view glsl) {
    if (glsl.size() != 2608 && glsl.size() != 3221 && glsl.size() != 3762 &&
        glsl.size() != 3128 && glsl.size() != 1861 && glsl.size() != 2109) return Kind::Other;
    std::uint64_t hash = 14695981039346656037ull;
    for (unsigned char c : glsl) hash = (hash ^ c)*1099511628211ull;
    if ((glsl.size() == 2608 && hash == 0xf49269dc809c06e6ull) ||
        (glsl.size() == 3221 && hash == 0xab08a690823c1b58ull) ||
        (glsl.size() == 3762 && hash == 0x0c7d65b8ebd6195full)) return Kind::Grass;
    if (glsl.size() == 3128 && hash == 0xf8c8e979a9407976ull) return Kind::Grass;
    if ((glsl.size() == 1861 && hash == 0xa3613429f4f5616dull) ||
        (glsl.size() == 2109 && hash == 0x18bf40f81a118ed2ull)) return Kind::Leaf;
    return Kind::Other;
}

// Without DepthReplacing, the AMD mode runs the tests even for samples
// discarded by alpha. Supply the original single-sample depth after alpha
// and allow the device to cull conservatively before shading.
inline std::string dualTests(const std::string& glsl) {
    if (identify(glsl) == Kind::Other) return {};
    std::string result = glsl;
    result.insert(glsl.find('\n')+1,
                  "#extension GL_AMD_shader_early_and_late_fragment_tests : require\n"
                  "layout(early_and_late_fragment_tests_amd) in;\n"
                  "layout(depth_unchanged) out float gl_FragDepth;\n");
    constexpr std::string_view compare = "    d3d_alpha_test(oC0.a);\n";
    const auto at = result.find(compare);
    if (at == result.npos || result.find(compare, at+1) != result.npos) return {};
    result.insert(at+compare.size(), "    gl_FragDepth = gl_FragCoord.z;\n");
    return result;
}

inline bool allowed(Kind kind, bool grass, bool leaves, bool demote) {
    return kind == Kind::Grass ? grass && demote : kind == Kind::Leaf && leaves;
}

// The reviewed grass program leaves alpha untouched in all remaining
// operations. Both leaf programs use the sampled alpha directly. Fog keeps it.
inline std::string early(const std::string& glsl, Kind kind) {
    if (kind == Kind::Other || identify(glsl) != kind) return {};
    const auto start = glsl.find("void shader_main() {\n")+21;
    const auto end = glsl.find("\n}", start)+1;
    const auto call = glsl.find("    d3d_alpha_test(oC0.a);\n", end);
    std::string output = glsl.substr(0, start);
    std::string_view body(glsl.data()+start, end-start);
    std::string_view ops[24];
    unsigned count = 0;
    while (!body.empty()) {
        auto sep = body.find('\n');
        if (sep == body.npos || count >= 24) return {};
        sep = body.find('\n', sep+1);
        if (sep == body.npos) return {};
        ops[count++] = body.substr(0, sep+1);
        body.remove_prefix(sep+1);
    }
    const bool blades = kind == Kind::Grass;
    if (blades && count != 10 && count != 19 && count != 15 && count != 24) return {};
    if (!blades && count != 3 && count != 6) return {};
    // GRASS2002 through 2005 differ in their auxiliary texture reads.
    // In particular, 2005 uses r0 for shadow terms before its diffuse
    // fetch. Restore the entire diffuse register at its original site.
    const unsigned fetch = count == 24 ? 11 : count == 19 ? 4 : count == 15 ? 2 : 0;
    output += ops[fetch];
    if (blades) for (auto i : {count-6, count-4, count-2}) output += ops[i];
    output += "    d3d_alpha_test(r0.w);\n";
    if (fetch) output += "    vec4 benchDiffuse = r0;\n";
    for (unsigned i = 0; i < count; ++i) {
        if (i == fetch) {
            if (fetch) output += "    r0 = benchDiffuse;\n";
            continue;
        }
        if (blades && (i == count-6 || i == count-4 || i == count-2)) continue;
        output += ops[i];
    }
    output.append(glsl, end, call-end);
    output.append(glsl, glsl.find('\n', call)+1);
    if (blades) {
        // Preserve uniform control flow for the two implicit-LOD shadow
        // samples. A conventional early discard would not guarantee it.
        output.replace(output.find("discard;"), 8, "demote;");
        output.insert(output.find('\n')+1, "#extension GL_EXT_demote_to_helper_invocation : require\n");
    }
    return output;
}
} // namespace vegetation
