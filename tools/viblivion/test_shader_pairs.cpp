#include "ShaderPairLogic.h"
#include <cassert>
#include <initializer_list>

int main() {
    using namespace shaderpair;
    for (std::uint64_t base : {std::uint64_t{0},std::uint64_t{100},std::uint64_t{1}<<40}) {
        for (auto i=1u; i<=4; ++i) {
            assert(!reference(base+i,0));
            assert(reference(base+i,1) == (i==1 || i==4));
            assert(reference(base+i,2) == (i==2 || i==3));
        }
    }
    const auto flags = state(true,true,5,128,false,0,true);
    assert(flags != state(true,true,7,128,false,0,true));
    assert(flags != state(false,true,5,128,false,0,true));
    assert(flags != state(true,true,5,127,false,0,true));
    assert(flags != state(true,true,5,128,true,0,true));
    assert(flags != state(true,true,5,128,false,1,true));
    assert(flags != state(true,true,5,128,false,0,false));
    Work a,b,c;
    a.append(1,2,flags,true,false);
    a.append(3,4,flags,true,false);
    b.append(1,2,flags,false,true);
    b.append(3,4,flags,false,true);
    c.append(3,4,flags,false,false);
    c.append(1,2,flags,false,false);
    assert(a.originals == 2 && b.specialized == 2);
    assert(a.elements == 6 && a.draws == 2 && a.signature == b.signature);
    assert(a.signature != c.signature);
}
