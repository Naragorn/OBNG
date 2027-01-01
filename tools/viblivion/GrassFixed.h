#pragma once
#include "GrassSurvey.h"

namespace grassbench {
inline bool packetHeader(const Header& h, U width, U height) {
    return !std::memcmp(h.magic,"OBFIX002",8) && h.stride == sizeof(Row) && h.size == maxBatch &&
           h.written && h.written <= maxBatch && h.width == width && h.height == height;
}

inline bool packetRow(const Header& h, const Row& r, U i) {
    return r.sequence == i+1 && r.replay && r.replay <= 4 && r.width == h.width && r.height == h.height &&
           !r.ready && r.stride == 52 && r.primitive == 4 && r.tag == grass && r.vb && r.ib &&
           layout(r.vertices,r.first,r.triangles) && !r.states[12] && !r.states[13] && r.states[3] == 1 &&
           r.states[0] == 1 && r.states[6] == 1 && r.states[4] == 5 && r.states[5] == 10;
}

inline bool compatible(const Row& packet, const Row& live) {
    if (packet.vb != live.vb || packet.ib != live.ib || packet.vertices != live.vertices ||
        packet.width != live.width || packet.height != live.height ||
        std::memcmp(packet.states,live.states,sizeof(live.states))) return false;
    if ((!packet.textures[3][0] && !packet.textures[3][1]) ||
        std::memcmp(packet.textures[3],live.textures[3],2*sizeof(U))) return false;
    // The two loaders report nine and ten levels on the same diffuse
    // asset. Record the actual count and preserve the original resource.
    for (U i=0; i<8; ++i)
        if (i != 3 && packet.textures[0][i] != live.textures[0][i]) return false;
    return true;
}

inline bool atRoad(const Row& r) {
    auto& w = r.vs[12];
    const float relative = w[3] - 108139*w[0] - 8828*w[1] + 7241*w[2];
    return w[1] > .999f && relative > -24 && relative < 24;
}
} // namespace grassbench
