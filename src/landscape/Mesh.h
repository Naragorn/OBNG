#pragma once

#include "Colour.h"
#include "../engine/io/NifReader.h"

namespace terrain {
namespace nif = obng::engine::nif;
constexpr int Step = 8, Rows = Side / Step, Width = Rows + 1;
constexpr float Spacing = 128.f * Step, Extent = Rows * Spacing;
constexpr int Surface = Width * Width;
using Heights = std::array<float, Surface>;
using Centres = std::array<float, Rows*Rows>;
constexpr float Tolerance = 192.f;
struct Point { float x, y, z; };
static_assert(sizeof(Point) == 12 && sizeof(float) == 4 && sizeof(Word) == 2);

// Project stock strip triangles onto the sampling grid. Topmost wins on a vertical skirt.
inline void sample(Heights& grid, Point a, Point b, Point c) {
    const float bx = b.x-a.x, by = b.y-a.y, cx = c.x-a.x, cy = c.y-a.y;
    const float area = bx*cy - by*cx;
    if (std::abs(area) < 1.f) return;
    auto first = [](float low) { return std::max(0, int(std::ceil(low / Spacing))); };
    auto last = [](float high) { return std::min(Rows, int(std::floor(high / Spacing))); };
    int left = first(std::min({a.x,b.x,c.x})), right = last(std::max({a.x,b.x,c.x}));
    int bottom = first(std::min({a.y,b.y,c.y})), top = last(std::max({a.y,b.y,c.y}));
    for (int y = bottom; y <= top; ++y) {
        for (int x = left; x <= right; ++x) {
            float dx = x*Spacing-a.x, dy = y*Spacing-a.y;
            float u = (dx*cy-dy*cx)/area, v = (dy*bx-dx*by)/area;
            if (u < -1e-6f || v < -1e-6f || u+v > 1.000001f) continue;
            float& z = grid[y*Width+x];
            z = std::max(z, a.z + u*(b.z-a.z) + v*(c.z-a.z));
        }
    }
}

inline nif::Geometry geometry(View bytes) {
    nif::Reader reader{bytes};
    auto blocks = nif::Header(reader);
    check(blocks.size() == 2 &&
          ((blocks[0].type == "NiTriStrips" && blocks[1].type == "NiTriStripsData") ||
           (blocks[0].type == "NiTriShape" && blocks[1].type == "NiTriShapeData")),
          "expected two-block terrain geometry");
    for (auto& block : blocks) nif::ReadBlock(reader, block);
    check(blocks[0].data == 1 && reader.Word() == 1 && reader.Ref() == 0 &&
          reader.pos == bytes.size(), "invalid terrain root");
    return std::move(blocks[1].geo);
}

inline Heights originalMesh(View bytes) {
    Heights grid;
    grid.fill(-INFINITY);
    auto geo = geometry(bytes);
    std::vector<Point> vertices(geo.count);
    std::memcpy(vertices.data(), geo.streams[0].data(), vertices.size()*sizeof(Point));
    for (auto p : vertices)
        check(std::abs(p.x) <= Extent+1 && std::abs(p.y) <= Extent+1 && std::abs(p.z) < 1e6f, "bad vertex");
    if (geo.strips.empty()) {
        for (unsigned i = 0; i < geo.indices.size(); i += 3)
            sample(grid, vertices[geo.indices[i]], vertices[geo.indices[i+1]], vertices[geo.indices[i+2]]);
        return grid;
    }
    unsigned next = 0;
    for (unsigned n : geo.strips) {
        for (unsigned j = 2; j < n; ++j) {
            auto at = [&](int back) { return vertices[geo.indices[next+j-back]]; };
            sample(grid, at(2), at(1), at(0));
        }
        next += n;
    }
    return grid;
}

inline void join(Heights& grid, const Heights& other, int dx, int dy) {
    for (int y = std::max(0, dy); y <= Rows+std::min(0, dy); ++y) {
        for (int x = std::max(0, dx); x <= Rows+std::min(0, dx); ++x) {
            float& z = grid[y*Width+x];
            z = std::max(z, other[(y-dy)*Width+x-dx]);
        }
    }
}

struct Writer {
    Bytes data;
    template<class T> void put(T v) {
        auto n = data.size();
        data.resize(n + sizeof(v));
        std::memcpy(data.data()+n, &v, sizeof(v));
    }
    void word(std::uint32_t v) { put(v); }
    void small(unsigned v) {
        check(v <= UINT16_MAX, "strip overflow");
        put(Word(v));
    }
    void text(std::string_view s) { data.insert(data.end(), s.begin(), s.end()); }
    void type(std::string_view s) { word(unsigned(s.size())); text(s); }

    void header(Point origin) {
        text("Gamebryo File Format, Version 20.0.0.5\n");
        word(0x14000005);
        put(Byte(1));
        word(11); word(2); word(11);
        for (int i = 0; i < 3; ++i) small(1); // Empty export strings.
        small(2);
        type("NiTriStrips"); type("NiTriStripsData");
        small(0); small(1); word(0);
        word(0); word(0); word(nif::None); small(14);
        put(origin);
        for (int i = 0; i < 9; ++i) put(i%4 == 0 ? 1.f : 0.f);
        put(1.f); word(0); word(nif::None);
        word(1); word(nif::None); put(Byte(0));
    }
};

struct SurfaceMesh {
    std::vector<Point> vertices;
    std::vector<Word> strip;
};

inline SurfaceMesh triangulate(const Heights& grid, const Centres& centres) {
    std::vector<Point> vertices;
    vertices.reserve(Surface+4*Width+3900);
    for (int i = 0; i < Surface; ++i) {
        check(std::isfinite(grid[i]), "missing fallback terrain");
        vertices.push_back({(i%Width)*Spacing, (i/Width)*Spacing, grid[i]});
    }
    const float bottom = std::min(*std::min_element(grid.begin(), grid.end()),
                                  *std::min_element(centres.begin(), centres.end())) - 1024.f;
    // A single strip joined by degenerate triangles keeps one draw per tile.
    std::vector<Word> strip;
    auto pair = [&](int i, int a, int b) {
        if (!i && !strip.empty()) {
            strip.push_back(strip.back());
            strip.push_back(Word(a));
        }
        strip.push_back(Word(a));
        strip.push_back(Word(b));
    };
    strip.reserve(UINT16_MAX);
    for (int y = 0; y < Rows; ++y) {
        pair(0, (y+1)*Width, y*Width);
        for (int x = 0; x < Rows; ++x) {
            const Word nw = Word((y+1)*Width+x), ne = nw+1, se = Word(y*Width+x+1);
            const float h = centres[y*Rows+x];
            if (std::isfinite(h) && std::abs(h-(grid[nw]+grid[se])*.5f) > Tolerance) {
                Word centre = Word(vertices.size());
                vertices.push_back({(x+.5f)*Spacing, (y+.5f)*Spacing, h});
                // Three triangles around the centre, then the north triangle in reverse
                // strip parity. Repeated indices restart at NE, SE without another draw.
                strip.insert(strip.end(), {centre, se, ne, ne, centre, nw, nw, ne});
            }
            pair(x+1, ne, se);
        }
    }
    // Duplicate the perimeter downwards to cover a join to an untouched neighbour.
    for (auto [base, delta] : {std::pair{0,1}, {Rows,Width}, {Surface-1,-1}, {Rows*Width,-Width}}) {
        for (int i = 0; i < Width; ++i) {
            int j = base+i*delta;
            Point p = vertices[j];
            p.z = bottom;
            pair(i, j, int(vertices.size()));
            vertices.push_back(p);
        }
    }
    check(strip.size() <= UINT16_MAX, "terrain refinement exceeds strip capacity");
    return {std::move(vertices), std::move(strip)};
}

inline Bytes mesh(const Heights& grid, const Centres& centres, int xCell, int yCell) {
    auto [vertices, strip] = triangulate(grid, centres);
    auto [lo, hi] = std::minmax_element(vertices.begin(), vertices.end(),
                                        [](Point a, Point b){ return a.z < b.z; });
    const float bottom = lo->z, top = hi->z;
    Writer w;
    w.data.reserve(16 + vertices.size()*20 + strip.size()*2 + 256);
    w.header({xCell*4096.f, yCell*4096.f, 0.f});
    w.word(0); w.small(unsigned(vertices.size())); w.small(0); w.put(Byte(1));
    for (auto p : vertices) w.put(p);
    w.small(0x1001); w.put(Byte(0)); // One UV set, no vertex normals.
    w.put(Point{Extent/2, Extent/2, (bottom+top)/2});
    w.put(std::sqrt(Extent*Extent/2 + (top-bottom)*(top-bottom)/4) + 1);
    w.put(Byte(0));
    for (auto p : vertices) { w.put(p.x/Extent); w.put(p.y/Extent); }
    w.small(0); w.word(nif::None);
    w.small(unsigned(strip.size()-2)); w.small(1); w.small(unsigned(strip.size())); w.put(Byte(1));
    for (auto v : strip) w.put(v);
    w.word(1); w.word(0);
    return std::move(w.data);
}
} // namespace terrain
