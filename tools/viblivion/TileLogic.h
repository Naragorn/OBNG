#pragma once
#include <cstdint>
#include <cmath>

namespace grasstile {
using Register = float[4];

// Only a cost estimate. A miss always draws the same geometry once.
// Probe every eighth instance of the reviewed 228-group batches, ignoring
// c22 which can be a shader-local constant. Use this eye's projection.
inline bool nearby(const Register* c, unsigned indices) {
    if (!c || (indices != 6840 && indices != 13680)) return false;
    const auto dot = [](const Register& row, const Register& p) {
        return row[0]*p[0] + row[1]*p[1] + row[2]*p[2] + row[3];
    };
    for (unsigned i = 20; i < 248; i += 8) {
        const float w = dot(c[12],c[i]);
        if (w > 0 && w < 1050 && std::abs(dot(c[9],c[i])) < w+128 &&
            std::abs(dot(c[10],c[i])) < w+128) return true;
    }
    return false;
}

// Only full single-sample, origin-aligned targets in the paired workload.
// Interior boundaries align to 2x2 derivative groups. A terminal partial
// tile retains the original right and bottom edges.
template<class Issue>
unsigned divide(unsigned width, unsigned height, unsigned edge, Issue issue) {
    if ((edge != 512 && edge != 1024) || width < 1280 || height < 800 ||
        width > 4096 || height > 4096) return 0;
    unsigned count = 0;
    for (unsigned y = 0; y < height; y += edge) {
        for (unsigned x = 0; x < width; x += edge) {
            issue(x, y, width-x < edge ? width-x : edge, height-y < edge ? height-y : edge);
            ++count;
        }
    }
    return count;
}
} // namespace grasstile
