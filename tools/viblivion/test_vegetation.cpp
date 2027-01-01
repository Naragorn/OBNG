// Check the reviewed private translations, never ship the package or generated source.
#include "FogLogic.h"
#include "DxsoTranslator.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <strings.h>

static void check(const std::string& glsl, vegetation::Kind kind) {
    using namespace vegetation;
    assert(identify(glsl) == kind);
    auto modified = glsl;
    modified.back() ^= 1;
    assert(identify(modified) == Kind::Other);
    assert(early(modified, kind).empty());
    assert(benchfog::specialize(modified).empty());
    const auto fixed = benchfog::specialize(glsl);
    const auto main = glsl.find("void shader_main()");
    assert(main != glsl.npos && fixed.find("benchKey & 15") != fixed.npos);
    assert(fixed.find("benchKey & 16") != fixed.npos && fixed.find("benchKey & 32") != fixed.npos);
    assert(fixed.substr(fixed.find("void shader_main()")) == glsl.substr(main));
    assert(fixed.substr(fixed.find("void d3d_alpha_test")) == glsl.substr(glsl.find("void d3d_alpha_test")));
    assert(early(glsl, Kind::Other).empty());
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
        ++seen;
    }
    assert(seen == 6);
    fclose(f);
}
