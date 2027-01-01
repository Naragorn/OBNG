#include "GrassOrder.h"
#include <cassert>
#include <limits>
#include <random>
#include <vector>

using namespace grassorder;

static void vertices() {
    for (Word n : {6840,9120}) {
        const auto step=n/kCapacity;
        std::vector<std::uint8_t> bytes(n*52);
        for (Word i=0;i<n;++i) {
            const float p[]={3,4,50};
            const float index=float(i/step);
            std::memcpy(&bytes[i*52],p,sizeof p);
            std::memcpy(&bytes[i*52+48],&index,4);
        }
        const auto m=extent(bytes.data(),52,n);
        assert(m && m.xy==5 && m.z==50);
        assert(!extent(nullptr,52,n) && !extent(bytes.data(),48,n) && !extent(bytes.data(),52,n-1));
        for (auto k : {0,12,24,44,47}) {
            bytes[(n-1)*52+k]^=1;
            assert(!extent(bytes.data(),52,n));
            bytes[(n-1)*52+k]^=1;
        }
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
        for (Word j=20;j<248;++j) c[j][1]=900;
    }
};

static void branches() {
    Scene s;
    auto& c=s.c;
    Plan p{};
    Extent m{55,90};
    assert(!select(p,nullptr,5,m) && !select(p,c,4,m) && !select(p,c,229,m) && !select(p,c,228,{}));
    assert(!select(p,c,228,m));
    c[24][1]=100;
    assert(select(p,c,5,m) && p.begin==3 && p.end==5 && p.index[3]==4 && p.index[4]==3);
    c[24][1]=800;
    assert(!select(p,c,5,m));
    c[24][1]=100;
    c[11][3]=10;
    assert(!select(p,c,5,m));
    c[11][3]=-10;
    c[11][0]=0.001f;
    assert(!select(p,c,5,m));
    c[11][0]=0;
    c[24][1]=900;
    c[247][1]=100;
    assert(select(p,c,228,m) && p.begin==211 && p.end==228);
}

static void permutations() {
    Scene s;
    auto& c=s.c;
    std::mt19937 rng(228);
    std::uniform_real_distribution<float> z(-100,3500),shift(-100,100);
    c[4][1]=1;
    c[4][2]=25;
    const auto v=view(c);
    Extent mesh{43,109};
    unsigned changed=0;
    for (int trial=0;trial<250;++trial) {
        Plan p{};
        for (Word i=23;i<248;++i) {
            c[i][1]=z(rng);
            c[i][3]=shift(rng);
        }
        assert(grassopaque::eligible(c,209,228));
        if (!select(p,c,228,mesh)) continue;
        ++changed;
        Word rank[kCapacity]{};
        Register output[kCapacity];
        std::memcpy(output,c+20,sizeof output);
        for (Word i=3;i<kCapacity;++i) {
            const auto j=p.index[i];
            assert(j>=3 && j<kCapacity && !rank[j]);
            rank[j]=i;
            if (i<p.begin || i>=p.end) assert(i==j);
            std::memcpy(output[i],c[20+j],16);
        }
        for (Word i=3;i<kCapacity;++i) {
            assert(!std::memcmp(output[rank[i]],c[20+i],16));
            const auto a=interval(v,mesh,c[20+i]);
            for (Word j=i+1;j<kCapacity;++j) {
                if (rank[i]<rank[j]) continue;
                const auto b=interval(v,mesh,c[20+j]);
                assert(b.high>0 && b.high<a.low*v.separation);
                assert(1-9.0/b.high < 1-11.0/a.low);
            }
        }
        assert(!std::memcmp(output,c+20,48));
    }
    assert(changed>240);
}

int main() {
    vertices();
    branches();
    permutations();
}
