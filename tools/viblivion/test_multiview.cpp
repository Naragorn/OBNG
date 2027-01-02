#include "MultiviewShader.h"
#include "MvPlan.h"
#include "MvUniform.h"
#include <cassert>
#include <random>
#include <vector>

static void limits() {
    stereo_plan::Limits ok{true,2,3,8,8,8,4};
    assert(ok.supported());
    for (unsigned field=0;field<7;++field) {
        auto bad=ok;
        switch (field) {
        case 0: bad.multiview=false; break;
        case 1: --bad.views; break;
        case 2: --bad.sets; break;
        case 3: --bad.dynamic; break;
        case 4: --bad.perStage; break;
        case 5: --bad.total; break;
        case 6: --bad.push; break;
        }
        assert(!bad.supported());
    }
}

using List = std::vector<unsigned>;
static unsigned sequence(const List& left,const List& right) {
    unsigned l=0,r=0,pairs=0;
    stereo_plan::merge(left.size(),right.size(),
        [&](unsigned i,unsigned j) { return left.at(i)==right.at(j); },
        [&](unsigned mask,unsigned i,unsigned j) {
            assert(i==l && j==r && mask>=1 && mask<=3);
            if (mask==3) {
                ++pairs;
                assert(left.at(i)==right.at(j));
            }
            if (mask&1) ++r;
            if (mask&2) ++l;
        });
    assert(l==left.size() && r==right.size());
    return pairs;
}

static void order() {
    assert(!sequence({1},{}));
    assert(!sequence({},{1}));
    assert(!sequence({},{}));
    assert(sequence({1,3,4,5},{1,2,3,5})==3);
    assert(sequence({1,2,2,3},{1,2,3})==3);
    assert(sequence({1,2,3},{1,2,2,3})==3);
    std::mt19937 rng(185);
    for (unsigned run=0;run<1000;++run) {
        List x(rng()%97),y(rng()%97);
        for (auto& i:x) i=rng()%10;
        for (auto& j:y) j=rng()%10;
        sequence(x,y);
        assert(sequence(x,x)==x.size());
    }
}

static void shaders() {
    using stereo_shader::pixelInputs;
    assert(pixelInputs("} psc;\npsc.c[0]*psc.c[6]+psc.c[0]")==65);
    assert(pixelInputs("psc.c[63].x")==(uint64_t(1)<<63));
    for (auto s: {"psc.c[a]", "psc.c[64]", "psc.c[-1]", "psc.c[3 + 1]", "psc.c["})
        assert(pixelInputs(s)==UINT64_MAX);
    const std::string source =
        "#version 450\n"
        "layout(set = 1, binding = 0, std140) uniform VSConsts {\n"
        "    vec4 c[24];\n} vsc;\n"
        "void main() {\n    gl_Position = vsc.c[int(a[0])].xyzw;\n}\n";
    auto variant=stereo_shader::variant(source);
    assert(variant.find("set = 2, binding = 0")!=variant.npos);
    assert(variant.find("gl_ViewIndex == 0 ? vsc.c[int(a[0])] : mv_vsc.c[int(a[0])]")!=variant.npos);
    assert(variant.find("mv_views &")!=variant.npos);
    assert(variant.find("gl_CullDistance[0]")!=variant.npos);
    assert(variant.find("gl_Position = vec4")==variant.npos);
    assert(stereo_shader::variant(variant).empty());
    assert(stereo_shader::variant(source.substr(2)).empty());
    auto broken=source;
    broken.erase(broken.find("])"),1);
    assert(stereo_shader::variant(broken).empty());
}

static void uniforms() {
    stereo_uniform::Group span;
    const uint64_t sizes[4] = {528,384,432,0};
    assert(span.plan(sizes,256));
    assert(!span.offset[0] && span.offset[1]==768 && span.offset[2]==1280 && span.bytes==1792);
    assert(span.fits(UINT32_MAX-1792) && !span.fits(UINT32_MAX-1791));
    assert(!span.plan(sizes,0) && !span.plan(sizes,7));
    assert(!span.plan({~uint64_t(0),16,16,16},256));
    assert(!span.plan({16,0,16,16},4));
    assert(span.plan({16,16,16,16},16) && span.bytes==64);
}

int main() {
    uniforms();
    limits();
    order();
    shaders();
}
