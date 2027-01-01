#include "GrassFixed.h"
#include <cassert>

using namespace grassbench;

int main() {
    Header h{};
    initialize(h,1,4036,3376);
    assert(!packetHeader(h,4036,3376));
    std::memcpy(h.magic,"OBFIX002",8);
    h.size=maxBatch;
    h.written=1;
    assert(packetHeader(h,4036,3376));
    assert(!packetHeader(h,1280,800));
    h.written=maxBatch+1;
    assert(!packetHeader(h,4036,3376));
    h.written=1;
    Row row{};
    row.sequence=row.replay=1;
    row.width=h.width;
    row.height=h.height;
    row.stride=52;
    row.primitive=4;
    row.tag=grass;
    row.vb=2;
    row.ib=5;
    row.vertices=vertices10;
    row.triangles=2280;
    row.states[0]=row.states[3]=row.states[6]=1;
    row.states[4]=5;
    row.states[5]=10;
    row.textures[3][0]=42;
    assert(packetRow(h,row,0));
    auto other=row;
    assert(compatible(row,other));
    other.textures[0][3]=10;
    assert(compatible(row,other));
    other.textures[0][4]=10;
    assert(!compatible(row,other));
    other=row;
    ++other.textures[3][0];
    assert(!compatible(row,other));
    other=row;
    ++other.vb;
    assert(!compatible(row,other));
    other=row;
    other.states[12]=1;
    assert(!packetRow(h,other,0) && !compatible(row,other));
    assert(!atRoad(row));
    row.vs[12][1]=1;
    row.vs[12][3]=8828;
    assert(atRoad(row));
    unsigned char data[64]{};
    const auto one=blocks(data,16,4,4);
    assert(one && one==blocks(data,32,1,1));
    data[16]=5;
    assert(one==blocks(data,32,4,4));
    assert(blocks(data,32,4,5)!=blocks(data,16,4,5));
    assert(!blocks(nullptr,16,4,4) && !blocks(data,15,4,4) && !blocks(data,-1,4,4));
    row.first=3;
    assert(!packetRow(h,row,0));
}
