// Check the reviewed private translations, never ship the package or generated source.
#include "QuadLogic.h"
#include "VegetationMask.h"
#include "DxsoTranslator.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <strings.h>

#ifdef BENCH_SHADER_KEYS
// Use the pinned private compiler's actual cache naming code in this
// standalone test. The negative control is only a string for key lookup.
#include "ShaderCompiler.cpp"
static std::string cacheKey(const std::string& glsl) {
    rhi::vk::Hash128 h;
    h.Add(rhi::vk::kCacheSalt, sizeof(rhi::vk::kCacheSalt));
    h.Add("frag",4);
    h.Add(glsl.data(), glsl.size());
    return h.Hex();
}

static void printKeys(const char* name, const std::string& glsl) {
#ifdef BENCH_MASK_KEYS
    printf("%s %s %s\n",name,cacheKey(glsl).c_str(),cacheKey(vegetation::sampleCoverage(glsl)).c_str());
#else
    auto bare = glsl;
    bare.insert(bare.find('\n')+1,
                "#extension GL_AMD_shader_early_and_late_fragment_tests : require\n"
                "layout(early_and_late_fragment_tests_amd) in;\n");
    printf("%s %s %s %s\n",name,cacheKey(glsl).c_str(),cacheKey(bare).c_str(),
           cacheKey(vegetation::dualTests(glsl)).c_str());
#endif
}
#endif

static void check(const std::string& glsl, vegetation::Kind kind) {
    using namespace vegetation;
    assert(identify(glsl) == kind);
    auto mask = sampleCoverage(glsl);
    assert(mask.find("discard;")==mask.npos);
    auto init = mask.find("gl_SampleMask[0] = -1;");
    auto cmp = mask.find("gl_SampleMask[0] = pass ? -1 : 0;");
    assert(init < mask.find("if (d3d_alpha_on == 0)") && init < mask.find("if (func == 8)"));
    assert(cmp != mask.npos && init < cmp && cmp < mask.find("void shader_main()"));
    mask.replace(cmp, std::strlen("gl_SampleMask[0] = pass ? -1 : 0;"), "if (!pass) discard;");
    mask.erase(init-4, std::strlen("    gl_SampleMask[0] = -1;\n"));
    assert(mask==glsl && sampleCoverage(glsl+' ').empty());
    auto modified = glsl;
    modified.back() ^= 1;
    assert(identify(modified) == Kind::Other);
    assert(early(modified, kind).empty());
    assert(dualTests(modified).empty());
    auto dual = dualTests(glsl);
    const std::string modes = "#extension GL_AMD_shader_early_and_late_fragment_tests : require\n"
                              "layout(early_and_late_fragment_tests_amd) in;\n"
                              "layout(depth_unchanged) out float gl_FragDepth;\n";
    assert(dual.find(modes) == glsl.find('\n')+1);
    const std::string depth = "    gl_FragDepth = gl_FragCoord.z;\n";
    const std::string compare = "    d3d_alpha_test(oC0.a);\n";
    assert(dual.find(compare+depth) != dual.npos);
    dual.erase(dual.find(depth), depth.size());
    assert(dual.erase(dual.find(modes), modes.size()) == glsl);
    assert(benchfog::specialize(modified).empty());
    const auto fixed = benchfog::specialize(glsl);
    const auto main = glsl.find("void shader_main()");
    assert(main != glsl.npos && fixed.find("benchKey & 15") != fixed.npos);
    assert(fixed.find("benchKey & 16") != fixed.npos && fixed.find("benchKey & 32") != fixed.npos);
    assert(fixed.substr(fixed.find("void shader_main()")) == glsl.substr(main));
    assert(fixed.substr(fixed.find("void d3d_alpha_test")) == glsl.substr(glsl.find("void d3d_alpha_test")));
    assert(early(glsl, Kind::Other).empty());
    const auto grouped = grassquad::specialize(glsl);
    assert(grassquad::specialize(modified).empty());
    assert(grouped.empty() == (kind != Kind::Grass));
    if (kind == Kind::Grass) {
        const auto vote = grouped.find("subgroupQuadAny(");
        const auto reject = grouped.find("if (!benchKeepLane) discard;");
        assert(grouped.find("layout(quad_derivatives) in;") < vote);
        assert(grouped.find("layout(full_quads) in;") < vote);
        assert(grouped.find("texture(s0,") < vote && vote < reject && reject < grouped.find("void main()"));
        assert(grouped.find("!gl_HelperInvocation") < reject);
        assert(grouped.find("demote;") == grouped.npos && grouped.find("d3d_alpha_test") == grouped.npos);
        for (auto sampler : {"texture(s1,", "texture(s2,", "texture(s3,"}) {
            if (glsl.find(sampler) == glsl.npos) continue;
            const auto at = grouped.find(sampler);
            assert(vote < at && at < reject);
        }
    }
    const auto result = early(glsl, kind);
    const auto fetch = result.find("texture(s0,");
    const auto test = result.find("d3d_alpha_test(r0.w);");
    assert(fetch != result.npos && fetch < test && test < result.find("oC0 = r0;"));
    assert(result.find("d3d_alpha_test(oC0.a);") == result.npos);
    assert(result.find("demote;") != result.npos ? kind == Kind::Grass : kind == Kind::Leaf);
    if (kind == Kind::Grass) {
        assert(result.find("discard;") == result.npos);
        assert(result.find("r0.w * t5.w;") < test);
        for (auto sampler : {"texture(s1,", "texture(s2,", "texture(s3,"})
            assert(test < result.find(sampler));
        if (glsl.find("texture(s1,") != glsl.npos)
            assert(result.find("r0 = benchDiffuse;") > result.find("texture(s1,"));
    }
    for (bool grass : {false,true}) for (bool leaf : {false,true}) for (bool feature : {false,true}) {
        assert(grassquad::enabled(grass, feature, kind) == (kind == Kind::Grass && grass && feature));
        assert(!grassquad::enabled(grass, feature, Kind::Other));
        assert(!allowed(Kind::Other, grass, leaf, feature));
        assert(allowed(kind, grass, leaf, feature) == (kind == Kind::Grass ? grass && feature : leaf));
    }
}

int main(int argc, char** argv) {
    assert(argc == 2);
    auto* f = fopen(argv[1], "rb");
    std::uint32_t header[3];
    assert(f && fread(header, 12, 1, f) == 1);
    unsigned seen = 0;
    for (unsigned i=0; i<header[1]; ++i) {
        char name[257]{};
        std::uint32_t bytes;
        assert(fread(name,256,1,f) && fread(&bytes,4,1,f) && bytes && !(bytes%4) && bytes <= 262144);
        std::vector<std::uint32_t> code(bytes/4);
        assert(fread(code.data(),bytes,1,f));
        bool grass = !strcasecmp(name, "GRASS2004.pso") || !strcasecmp(name, "GRASS2005.pso") ||
                     !strcasecmp(name, "GRASS2002.pso") || !strcasecmp(name, "GRASS2003.pso");
        if (!grass && strcasecmp(name, "STLEAF2000.pso") && strcasecmp(name, "STLEAF2001.pso")) continue;
        std::string source, err;
        rhi::vk::DxsoShaderInfo info{};
        assert(rhi::vk::TranslateDxso(code.data(),code.size(),{},source,info,err));
        check(source, grass ? vegetation::Kind::Grass : vegetation::Kind::Leaf);
#ifdef BENCH_SHADER_KEYS
        printKeys(name,source);
#endif
        ++seen;
    }
    assert(seen == 6);
    fclose(f);
}
