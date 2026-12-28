#pragma once
#include <cstdint>

namespace trees {
struct Vertex {
    float x, y, z, u, v, nx, ny, nz;
};
struct Triangle { Vertex p[3]; };
struct Header {
    char magic[4];
    std::uint32_t form, seed, wood, foliage;
    char fingerprint[64], bark[260];
};
static_assert(sizeof(Triangle) == 96 && sizeof(Header) == 344);
}
