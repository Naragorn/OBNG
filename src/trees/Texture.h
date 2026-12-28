#pragma once
#include "../landscape/Colour.h"

namespace trees {
using namespace terrain;
struct Pixel { RGB rgb{}; float alpha{}; };
using Pixels = std::vector<Pixel>;

inline std::array<unsigned, 8> alphaTable(unsigned a, unsigned b) {
    std::array<unsigned, 8> table{a, b, 0, 0, 0, 0, 0, 255};
    unsigned steps = a > b ? 7 : 5;
    for (unsigned i = 1; i < steps; ++i) table[i+1] = ((steps-i)*a + i*b)/steps;
    return table;
}

inline void decode(Pixel* dst, unsigned stride, View data, unsigned at, unsigned code) {
    const bool bc1 = code == dds::kDxt1;
    unsigned colours = at + (bc1 ? 0 : 8);
    auto ends = dds::Load(data, colours), indices = dds::Load(data, colours+4);
    Word a = Word(ends), b = Word(ends >> 16);
    auto rgb = palette(a, b);
    if (!bc1 && a <= b) {
        rgb[2] = (rgb[0]*2+rgb[1])*(1.f/3);
        rgb[3] = (rgb[1]*2+rgb[0])*(1.f/3);
    }
    auto alpha = alphaTable(data[at], data[at+1]);
    std::uint64_t bits;
    std::memcpy(&bits, data.data()+at, 8);
    for (unsigned i = 0; i < 16; ++i) {
        unsigned key = (indices >> (2*i)) & 3;
        float coverage = 255;
        if (bc1 && a <= b && key == 3) coverage = 0;
        if (code == dds::kDxt3) coverage = float((bits >> (4*i)) & 15)*17;
        if (code == dds::kDxt5) coverage = float(alpha[(bits >> (16+3*i)) & 7]);
        dst[i/4*stride + i%4] = {rgb[key], coverage};
    }
}

struct Texture {
    unsigned width{}, height{};
    Pixels pixels;

    explicit Texture(View d) {
        check(dds::Header(d), "invalid tree texture");
        width = dds::Load(d, 16);
        height = dds::Load(d, 12);
        unsigned unit = dds::UnitSize(d);
        check(std::has_single_bit(width) && std::has_single_bit(height) && std::min(width,height) >= 4 &&
              std::max(width,height) <= 8192 && width*height <= 16777216 && unit >= 3 &&
              d.size() >= 128 + dds::LevelSize(unit,width,height), "unsupported or short tree texture");
        pixels.resize(width*height);
        unsigned pos = 128;
        if (unit >= 8) {
            for (unsigned y = 0; y < height; y += 4)
                for (unsigned x = 0; x < width; x += 4, pos += unit)
                    decode(&pixels[y*width+x], width, d, pos, dds::Load(d, 84));
        } else {
            unsigned red = dds::Load(d, 92) == 255 ? 0 : 2;
            bool alpha = dds::Load(d, 80) & 1;
            for (auto& p : pixels) {
                p = {{float(d[pos+red]), float(d[pos+1]), float(d[pos+2-red])}, alpha ? float(d[pos+3]) : 255.f};
                pos += unit;
            }
        }
    }
    Pixel sample(float u, float v) const {
        auto coord = [](float t, unsigned size) { return unsigned((t-std::floor(t))*size) & (size-1); };
        return pixels[coord(v,height)*width + coord(u,width)];
    }
};

// Fixed DXT5 endpoints quantize to eight steps. Keep the two sides of the alpha test distinct.
inline void block(const Pixel* src, int w, Bytes& out) {
    Block colours{};
    RGB sum{};
    int count = 0;
    for (int i = 0; i < 16; ++i) {
        const auto& p = src[(i/4%w)*w+i%4%w];
        if (p.alpha) { sum = sum+p.rgb; ++count; }
    }
    RGB fill = count ? sum*(1.f/count) : RGB{};
    std::uint64_t bits = 255;
    for (int i = 0; i < 16; ++i) {
        const auto& p = src[(i/4%w)*w+i%4%w];
        colours[i] = p.alpha ? p.rgb : fill;
        int level = std::clamp(int(p.alpha*(7.f/255)+.5f), 0, 7);
        if (p.alpha > 84) level = std::max(level, 3);
        unsigned index = level == 0 ? 1 : level == 7 ? 0 : unsigned(8-level);
        bits |= std::uint64_t(index) << (16+3*i);
    }
    auto pos = out.size();
    out.resize(pos+8);
    std::memcpy(out.data()+pos, &bits, 8);
    encode(colours, out);
}
}
