#include "GrassSurvey.h"
#include <cassert>
#include <limits>

using namespace grassbench;

int main() {
    Header h{};
    initialize(h,1,1280,800);
    assert(h.engine == 1 && h.size == capacity && room(h,0));
    assert(!room(h,maxBatch));
    h.written = capacity;
    assert(!room(h,0));
    h.written = 0;
    h.errors = 1;
    assert(!room(h,0));
    Schedule s{};
    assert(s.advance(1,10) && s.advance(1,11) && s.stamp == 10);
    assert(!s.advance(2,period+9) && !s.advance(2,period+10));
    assert(s.advance(3,period+10));
    assert(!s.advance(4,0));
    assert(!layout(0,0,10) && !layout(vertices10,0,0) && !layout(vertices20,0,21));
    assert(!layout(vertices10,1,10) && !layout(vertices10,30,2280));
    assert(layout(vertices10,0,2280) && layout(vertices10,30,2270));
    assert(layout(vertices20,0,4560) && layout(vertices20,60,4540));
    assert(!layout(vertices20,0,0xfffffff0u));
    assert(fingerprint("abc",3) == 0xe71fa2190541574bull);
    const U good[]{10,8,7,5}, empty[]{0,0,0,0}, bad[]{10,9,9,7}, missed[]{0xffffffffu,0,0,0};
    assert(consistent(good) && consistent(empty) && !consistent(bad) && !consistent(missed));
    const U large[]{0xfffffffeu,0xfffffffdu,0xfffffffdu,0};
    assert(!consistent(large));
}
