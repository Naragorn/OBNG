#include "GrassOpaque.h"
#include <cassert>
#include <limits>
#include <random>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace grassopaque;

static void stateTest() {
    const State stock{1,5,6,1,7,1,5,10,1,1,0,0,3,2};
    assert(allowed(stock));
    for (auto item : {&State::blend,&State::source,&State::destination,&State::operation,
         &State::writeMask,&State::alphaTest,&State::compare,&State::reference,&State::depth,
         &State::depthWrite,&State::stencil,&State::separateAlpha,&State::fill,&State::shade}) {
        State other=stock;
        other.*item ^= 1;
        assert(!allowed(other));
    }
}

struct Scene {
    Register c[248]{};
    Scene() {
        c[2][0]=c[2][1]=c[2][2]=1;
        c[5][2]=7000;
        c[5][3]=1000;
        c[9][0]=c[10][2]=c[11][1]=c[12][1]=1;
        c[11][3]=-10;
        for (Word i=20;i<248;++i) c[i][1]=1700;
    }
};

static void controls() {
    Scene scene;
    auto& c=scene.c;
    assert(eligible(c,100,228));
    assert(!eligible(nullptr,50,228) && !eligible(c,0,228) && !eligible(c,513,228));
    assert(!eligible(c,100,0) && !eligible(c,100,229));
    c[247][1]=5300;
    assert(eligible(c,100,227) && !eligible(c,100,228));
    c[247][1]=10000;
    assert(eligible(c,100,228));
    c[247][1]=5300;
    c[247][0]=15000;
    assert(eligible(c,100,228));
    c[247][3]=101;
    assert(!eligible(c,100,228));
    c[247][3]=std::numeric_limits<float>::quiet_NaN();
    assert(!eligible(c,100,228));
    c[247][3]=0;
    c[5][1]=-0.0f;
    assert(!eligible(c,100,228));
    c[5][1]=0;
    c[11][3]=0;
    assert(!eligible(c,100,228));
    c[11][3]=-10;
    c[11][0]=0.05f;
    assert(!eligible(c,100,228));

    Scene alias;
    alias.c[11][3]=5290;
    alias.c[12][3]=5300;
    for (Word i=20;i<248;++i) alias.c[i][1]=-4200;
    assert(eligible(alias.c,100,2) && !eligible(alias.c,100,3));
}

static void corners() {
    std::mt19937 rng(322);
    std::uniform_real_distribution<float> position(-6500,6500), scale(-100,100);
    Scene scene;
    auto& c=scene.c;
    c[4][2]=27;
    const auto projection=trim::Project(c,140);
    unsigned accepted=0, rejected=0;
    for (int i=0;i<20000;++i) {
        Register p{position(rng),position(rng),position(rng),scale(rng)};
        const auto limit=0.98f*c[5][2]-64;
        if (!nearOrOutside(projection,limit*limit,p)) { ++rejected; continue; }
        ++accepted;
        if (projection.Hidden(p)) continue;
        const double radius=140*(1+0.01*std::abs(p[3]))+27;
        for (unsigned bits=0;bits<8;++bits) {
            const double x=p[0]+(bits&1 ? radius : -radius);
            const double y=p[1]+(bits&2 ? radius : -radius);
            const double z=p[2]+(bits&4 ? radius : -radius);
            const double length=std::sqrt(x*x+z*z+(y-10)*(y-10)+y*y);
            assert(length>0 && length<c[5][2]);
        }
    }
    assert(accepted && rejected);
}

static void package(const char* path) {
    auto* f=std::fopen(path,"rb");
    std::uint32_t header[3];
    assert(f && std::fread(header,12,1,f)==1);
    unsigned vs=0,ps=0;
    for (unsigned i=0;i<header[1];++i) {
        char name[257]{};
        std::uint32_t n;
        assert(std::fread(name,256,1,f) && std::fread(&n,4,1,f) && n && n<=262144);
        std::vector<std::uint8_t> bytes(n);
        assert(std::fread(bytes.data(),n,1,f));
        const auto vertex=std::strcmp(name,"GRASS2030.vso")==0;
        const auto pixel=std::strcmp(name,"GRASS2004.pso")==0;
        assert(program(bytes.data(),n)==(vertex || pixel));
        vs+=vertex;
        ps+=pixel;
        if (vertex || pixel) {
            assert(!program(bytes.data(),n-1));
            bytes[n/2]^=1;
            assert(!program(bytes.data(),n));
        }
    }
    assert(std::fclose(f)==0 && vs==1 && ps==1);
}

int main(int argc, char** argv) {
    assert(!program(nullptr,652));
    if (argc==2) package(argv[1]);
    stateTest();
    controls();
    corners();
}
