// The generated source and the stock bytecode stay in the private tree.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
#include "DxsoTranslator.h"
#include "ShadowMask.h"
#ifdef BENCH_GRAD_KEYS
#include "ShaderCompiler.cpp"
static std::string key(const std::string& glsl) {
    rhi::vk::Hash128 h;
    h.Add(rhi::vk::kCacheSalt, sizeof(rhi::vk::kCacheSalt));
    h.Add("frag",4);
    h.Add(glsl.data(), glsl.size());
    return h.Hex();
}
#endif

static void check(const std::string& glsl) {
    const auto mask=shadowlod::build(glsl);
    const auto kill=mask.find("d3d_alpha_test(r0.w)");
    assert(kill!=mask.npos && mask.find("texture(s1, t2.xy)")<kill && mask.find("texture(s",kill)==mask.npos);
    assert(mask.find("textureLod(s2, t3.xy, 0.0)",kill)!=mask.npos && mask.find("demote")==mask.npos);
    assert(grassgrad::build(glsl,0).empty() && grassgrad::build(glsl,3).empty());
    for (unsigned mode : {1u,2u}) {
        const auto code=grassgrad::build(glsl,mode);
        const auto alpha=code.find("d3d_alpha_test(r0.w);");
        assert(code.find("r0 = texture(s0, t0.xy)")<alpha);
        assert(code.find(mode==1 ? "dFdyFine(t3.xy)" : "dFdyCoarse(t3.xy)")<alpha);
        assert(code.find("if (!pass) discard;")!=code.npos);
        assert(code.find("demote")==code.npos && code.find("texture(s",alpha)==code.npos);
        for (auto tap : {"textureGrad(s1, t2.xy, dx1, dy1)", "textureGrad(s2, t3.xy, dx2, dy2)"}) {
            const auto at=code.find(tap);
            assert(at!=code.npos && at>alpha);
        }
        assert(code.find("d3d_alpha_test(oC0.a);")==code.npos);
        auto changed=glsl;
        changed[0]^=1;
        assert(grassgrad::build(changed,mode).empty() && grassgrad::build(code,mode).empty());
    }
}

static void test_bindings() {
    using namespace shadowlod;
    constexpr Binding valid{256,256,44,1,1,2,2,0,0,0,0};
    static_assert(supported(valid));
    for (auto field : {&Binding::width,&Binding::height,&Binding::format,&Binding::levels,&Binding::samples,
                       &Binding::min,&Binding::mag,&Binding::mip,&Binding::first,&Binding::bias,&Binding::forced}) {
        auto wrong=valid;
        wrong.*field+=2;
        assert(!supported(wrong));
    }
}

int main(int argc,char** argv) {
    test_bindings();
    assert(argc==2);
    auto* f=std::fopen(argv[1],"rb");
    std::uint32_t header[3];
    assert(f && std::fread(header,12,1,f)==1);
    unsigned found=0;
    for (unsigned i=0;i<header[1];++i) {
        char name[257]{};
        std::uint32_t n;
        assert(std::fread(name,256,1,f) && std::fread(&n,4,1,f) && n && n<=262144 && !(n%4));
        std::vector<std::uint32_t> bytes(n/4);
        assert(std::fread(bytes.data(),n,1,f));
        if (std::strncmp(name,"GRASS",5)) continue;
        rhi::vk::DxsoShaderInfo info{};
        std::string glsl,error;
        assert(rhi::vk::TranslateDxso(bytes.data(),bytes.size(),{},glsl,info,error));
        if (std::strcmp(name,"GRASS2004.pso")) {
            assert(shadowlod::build(glsl).empty());
            for (unsigned mode : {1u,2u}) assert(grassgrad::build(glsl,mode).empty());
            continue;
        }
        ++found;
        check(glsl);
#ifdef BENCH_GRAD_KEYS
        for (unsigned mode : {0u,1u,2u,3u})
            std::printf("%u %s\n",mode,key(mode==3 ? shadowlod::build(glsl) : mode ? grassgrad::build(glsl,mode) : glsl).c_str());
#endif
    }
    assert(std::fclose(f)==0 && found==1);
}
