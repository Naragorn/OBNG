#pragma once

// Private diagnostic format shared by the 32-bit D3D9 observer and x64 RHI.
// Store no handles or addresses. The clock is QPC or monotonic, in ns.
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace grassbench {
using U = std::uint32_t;
using Wide = std::uint64_t;
constexpr U capacity = 8192;
constexpr U maxBatch = 384;
constexpr Wide period = 2000000000;
constexpr U grass = 405;
constexpr U vertices10 = 6840, vertices20 = 9120;

struct Row {
    Wide stamp, frame, vb, ib;
    U width, height, vertices, first, triangles, stride, primitive, tag;
    U states[16];
    U textures[4][8];
    U samples[4];  // no writes: always, alpha only, depth only, both
    U ready, sequence, replay, live;
    float vs[248][4], ps[14][4];
};
static_assert(sizeof(Row) == 4480 && offsetof(Row, vs) == 288 && offsetof(Row, samples) == 256);

struct Header {
    char magic[8];
    U stride, size, written, errors, frames, engine;
    Wide interval;
    U issues, complete, pending, skipped, width, height;
};
static_assert(sizeof(Header) == 64);
struct Trace { Header header; Row rows[capacity]; };
static_assert(offsetof(Trace, rows) == 64);

inline void initialize(Header& h, U engine, U width, U height) {
    h = {{'O','B','G','R','A','S','0','2'}, sizeof(Row), capacity, 0, 0, 0, engine, period,
         0, 0, 0, 0, width, height};
}

inline Wide fingerprint(const void* data, U length) {
    auto bytes = static_cast<const std::uint8_t*>(data);
    Wide h = 14695981039346656037ull;
    for (U i=0; i<length; ++i) h = (h ^ bytes[i])*1099511628211ull;
    return h;
}

inline Wide blocks(const void* ptr, int pitch, U width, U height) {
    if (!ptr || !width || width > 4096 || !height || height > 4096 || pitch <= 0 ||
        U(pitch) < ((width+3)/4)*16 || pitch > 65536) return 0;
    const auto* bytes = static_cast<const std::uint8_t*>(ptr);
    Wide hash = 14695981039346656037ull;
    for (U y=0; y<(height+3)/4; ++y)
        hash = hash*1099511628211ull ^ fingerprint(bytes+y*U(pitch),((width+3)/4)*16);
    return hash;
}

inline bool layout(U vertices, U first, U triangles) {
    const U step = vertices == vertices10 ? 10 : vertices == vertices20 ? 20 : 0;
    return step && triangles && first%(3*step) == 0 && triangles%step == 0 &&
           Wide(first/3)+triangles <= 228*step;
}

inline bool consistent(const U (&s)[4]) {
    const auto both = s[3];
    return s[0] != 0xffffffffu && both <= s[1] && both <= s[2] &&
           Wide(s[1])+s[2] <= Wide(s[0])+both;
}

struct Schedule {
    Wide frame{}, stamp{}, last{};
    bool take{};
    bool advance(Wide number, Wide ns) {
        if (number == frame) return take;
        frame = number;
        stamp = ns;
        take = ns && (!last || ns-last >= period) && ns >= last;
        if (take) last = ns;
        return take;
    }
};

inline bool room(const Header& h, U outstanding) {
    return h.written < capacity && outstanding < maxBatch && !h.errors;
}
} // namespace grassbench
