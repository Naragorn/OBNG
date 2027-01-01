#include "TileLogic.h"
#include <cassert>
#include <vector>
#include <limits>

static void check(unsigned w, unsigned h, unsigned edge) {
    std::vector<unsigned char> hit(w*h);
    auto n = grasstile::divide(w,h,edge,[&](unsigned x,unsigned y,unsigned width,unsigned height) {
        assert(!(x%2 || y%2) && width && height && width <= edge && height <= edge);
        assert(x+width<=w && y+height<=h);
        for (unsigned r=y; r<y+height; ++r)
            for (unsigned col=x; col<x+width; ++col)
                assert(++hit[r*w+col] == 1);
    });
    assert(n == ((w+edge-1)/edge)*((h+edge-1)/edge));
    for (auto v : hit) assert(v==1);
}

int main() {
    using namespace grasstile;
    for (auto edge : {512,1024}) {
        check(4036,3376,edge);
        check(1280,800,edge);
        check(4096,4096,edge);
        check(2049,1537,edge);
    }
    auto fail=[](auto...){ assert(false); };
    assert(!divide(1600,900,0,fail) && !divide(1600,900,513,fail));
    assert(!divide(5000,900,512,fail) && !divide(1024,1024,512,fail) && !divide(2000,799,512,fail));
    Register registers[256]{};
    registers[9][0] = registers[10][1] = registers[12][2] = 1;
    assert(!nearby(nullptr,6840) && !nearby(registers,13680));
    registers[22][2] = 100;
    assert(!nearby(registers,13680));
    for (auto count : {6840,13680}) {
        registers[244][2] = 400;
        assert(nearby(registers,count) && !nearby(registers,count-1));
        registers[244][0] = 528;
        assert(!nearby(registers,count));
        registers[244][0] = 0;
        registers[244][2] = 1050;
        assert(!nearby(registers,count));
        registers[244][2] = std::numeric_limits<float>::quiet_NaN();
        assert(!nearby(registers,count));
    }
}
