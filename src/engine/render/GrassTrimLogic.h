#pragma once

#include <cmath>
#include <cstdint>

namespace obng::engine::render::grass_trim {

using Word = std::uint32_t;
struct Range {
    Word start;
    Word count;
};

// Only cut complete, contiguous, independently proven groups at the ends.
// A hole in the middle stays in the draw. Keep the original base and vertex range.
template<class Hidden>
inline Range Trim(Range original, Word perGroup, Word groups, Hidden hidden) {
    if (!perGroup || !groups || std::uint64_t{perGroup} * groups != original.count ||
        original.start + std::uint64_t{original.count} * 3 > 0x100000000ull) return original;
    Word lo = 0, hi = groups;
    while (lo < hi && hidden(lo)) ++lo;
    if (lo == hi) return {original.start, 0};
    while (hi > lo + 1 && hidden(hi - 1)) --hi;
    return {original.start + 3u * (perGroup * lo), perGroup * (hi - lo)};
}

constexpr Word kCapacity = 228;
struct Shape {
    Word vertices, triangles;
    float extent; // world axis bound before instance scale and wind
};

inline Shape Layout(Word vertices) {
    if (vertices == kCapacity * 40) return {40, 20, 0};
    if (vertices == kCapacity * 30) return {30, 10, 0};
    return {};
}

inline bool IndependentIndices(const std::uint16_t* indices, Shape shape) {
    if (!indices || !shape.vertices || !shape.triangles) return false;
    for (Word i = 0; i < kCapacity; ++i) {
        for (Word j = 0; j < 3 * shape.triangles; ++j) {
            if (Word(*indices++) - i * shape.vertices >= shape.vertices) return false;
        }
    }
    return true;
}

// The shader reads a single float selector and uses floor(selector) to
// address c20 onward. Only accept the exact integer sequence seen in game.
struct Vertex {
    float x, y, z, alpha, selector;
};

template<class Read>
inline float ExtentOf(Word vertices, Read read) {
    const auto stride = Layout(vertices).vertices;
    if (!stride) return 0;
    float bound = 0;
    for (Word i = 0; i < vertices; ++i) {
        const Vertex vertex = read(i);
        if (vertex.selector != float(i / stride) || !(std::abs(vertex.alpha) <= 1)) return 0;
        const float x = vertex.x, y = vertex.y, z = vertex.z;
        // The rotated XY basis is a unit vector and its perpendicular
        // cross product with a vector in [-1,1]^3. Round sqrt(3) up to 2.
        const float r = 2 * std::sqrt(x*x + y*y) + std::abs(z);
        if (!(r <= 512)) return 0;
        if (r > bound) bound = r;
    }
    return bound;
}

inline float Extent(Word vertices, const float* xyz, const float* rgba, const float* selectors) {
    if (!xyz || !rgba || !selectors) return 0;
    return ExtentOf(vertices, [&](Word i) {
        return Vertex{xyz[3*i], xyz[3*i+1], xyz[3*i+2], rgba[4*i+3], selectors[i]};
    });
}

using Register = float[4];
struct Projection {
    const Register* rows{};
    float extent{}, wind{}, farSquared{};
    float span[4]{};
    float margin{32};

    bool Hidden(const Register& p) const {
        if (!(std::abs(p[0]) <= 1e6f && std::abs(p[1]) <= 1e6f &&
              std::abs(p[2]) <= 1e6f && std::abs(p[3]) <= 100)) return false;
        const float radius = extent * (1 + 0.0101f * std::abs(p[3])) + wind;
        return Outside(p, radius);
    }

    bool Outside(const Register& p, float radius) const {
        float center[4], error[4];
        for (Word i = 0; i < 4; ++i) {
            const auto& r = rows[i];
            center[i] = p[0]*r[0] + p[1]*r[1] + p[2]*r[2] + r[3];
            error[i] = radius * span[i] + margin; // clip units, including cancellation in the dot products
        }
        const float w = center[3] + error[3];
        if (w < 0 || std::abs(center[0]) > w + error[0] || std::abs(center[1]) > w + error[1]) return true;
        // Only use zero fade under the stock alpha test. Clip length is
        // evaluated per vertex including w. A center alone cannot prove it.
        float lower = 0;
        for (Word i = 0; i < 4; ++i) {
            const float m = std::abs(center[i]) - error[i];
            if (m > 0) lower += m*m;
        }
        return lower > farSquared;
    }
};

// GRASS2030.vso and GRASS2004.pso, with alpha comparison GREATER.
// The patch reads the live device constants separately for every eye.
inline Projection Project(const Register* c, float extent) {
    if (!c || !(extent > 0 && extent <= 512) || c[2][0] != 1 || c[2][1] != 1 || c[2][2] != 1 ||
        !(std::abs(c[4][0]) <= 1 && std::abs(c[4][1]) <= 1 && std::abs(c[4][2]) <= 128 &&
          std::abs(c[4][3]) <= 1e6f) || c[5][0] != 0 || c[5][1] != 0 ||
        !(c[5][2] >= 1 && c[5][2] <= 1e6f && c[5][3] >= 1 && c[5][3] <= 1e6f)) return {};
    Projection out;
    out.rows = c + 9;
    out.extent = 1.1f * extent;
    out.wind = 1.1f * std::abs(c[4][2]) + 4;
    const float reach = (c[5][2] + c[5][3]) * 1.02f + 64;
    out.farSquared = reach * reach;
    for (Word i = 0; i < 4; ++i) {
        const auto& r = out.rows[i];
        if (!(std::abs(r[0]) <= 4 && std::abs(r[1]) <= 4 &&
              std::abs(r[2]) <= 4 && std::abs(r[3]) <= 4e6f)) return {};
        out.span[i] = std::abs(r[0]) + std::abs(r[1]) + std::abs(r[2]);
    }
    return out;
}

inline Range Projected(Range r, Shape shape, const Register* c, const Projection& view) {
    if (!c || !view.rows || !shape.triangles) return r;
    return Trim(r, shape.triangles, r.count / shape.triangles, [&](Word i) {
        // c22 also has a shader-local DEF. Do not rely on which value
        // the driver exposes to relative addressing at this index.
        constexpr Register literal = {-0.020833334f, -0.125f, 1, 0.5f};
        return view.Hidden(c[20+i]) && (i != 2 || view.Hidden(literal));
    });
}

inline Range Plan(Range r, Shape shape, const Register* c) {
    if (r.start || !shape.triangles || !r.count || r.count > shape.triangles * kCapacity) return r;
    return Projected(r, shape, c, Project(c, shape.extent));
}

}  // namespace obng::engine::render::grass_trim
