#include "FoldClear.h"
#include <array>
#include <cassert>
#include <cstdint>
#include <random>

namespace {
using namespace foldclear;
using Words=std::array<std::uint32_t,32>;
struct Targets {
    std::array<Words,6> attachments;
    Words input;
    unsigned layout;
    bool operator==(const Targets& b) const {
        return attachments==b.attachments && input==b.input && layout==b.layout;
    }
};

static void clear(Targets& targets,const State& s,std::uint32_t pattern) {
    for (unsigned a=0;a<6;++a) {
        const auto selected=a<4 ? (s.colours&(1u<<a))!=0 : a==4 ? s.depth : s.stencil;
        if (selected) targets.attachments[a].fill(pattern+a);
    }
}

static void draw(Targets& targets,std::uint32_t mask) {
    for (unsigned i=0;i<32;++i) {
        if (!(mask&(1u<<i))) continue;
        for (auto& plane : targets.attachments) plane[i]^=targets.input[i];
    }
}

static void compare() {
    std::mt19937 random(17);
    for (unsigned bits=0;bits<256;++bits) {
        const State s{bits&15,bool(bits&16),bool(bits&32),bool(bits&64),bool(bits&128)};
        assert(pending(s)==(bits>0 && bits<64));
        for (unsigned trial=0;trial<128;++trial) {
            Targets a{};
            for (auto& word : a.input) word=random();
            for (auto& plane : a.attachments) for (auto& word : plane) word=random();
            auto b=a;
            const auto pattern=random(),mask=random();
            clear(a,s,pattern);
            a.layout=1;
            draw(a,mask);
            if (!pending(s)) clear(b,s,pattern);
            b.layout=1;
            if (pending(s)) clear(b,s,pattern);
            draw(b,mask);
            assert(a==b);
        }
    }
}

static void gates() {
    for (unsigned a=0;a<3;++a) for (unsigned b=0;b<3;++b)
        for (unsigned c=0;c<3;++c) for (unsigned d=0;d<3;++d)
            assert(separate(a,b,c,d)==(a+c==3 && b+d==3));
    for (unsigned phase=0;phase<=3;++phase) {
        assert(!active(0,phase));
        for (unsigned i=1;i<=128;++i) {
            const bool inner=i%4==2 || i%4==3;
            assert(active(i,phase)==(!phase || (phase==1 && inner) || (phase==2 && !inner)));
        }
    }
}
} // namespace

int main() {
    gates();
    compare();
}
