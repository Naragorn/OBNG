#pragma once

#include "../engine/io/DdsMipmaps.h"
#include <array>
#include <cmath>
#include <stdexcept>

namespace terrain {
namespace dds = obng::engine::dds;
using Byte = std::uint8_t;
using Word = std::uint16_t;
using dds::Bytes;
using dds::View;
constexpr int Side = 1024;
inline void check(bool valid, const char* message) {
    if (!valid) throw std::runtime_error(message);
}

struct RGB {
    float r, g, b;
    RGB operator+(RGB v) const { return {r + v.r, g + v.g, b + v.b}; }
    RGB operator-(RGB v) const { return {r - v.r, g - v.g, b - v.b}; }
    RGB operator*(float f) const { return {r*f, g*f, b*f}; }
    float squared() const { return r*r + g*g + b*b; }
};

inline RGB unit(RGB v) {
    return v * (1.f / std::sqrt(v.squared()));
}

inline RGB unpack565(Word w) {
    return {float(w >> 11) * (255.f/31), float((w >> 5) & 63) * (255.f/63), float(w & 31) * (255.f/31)};
}

inline Word pack565(RGB p) {
    auto round = [](float c, int m) { return int(std::clamp(c, 0.f, 255.f) * (m / 255.f) + .5f); };
    return Word((round(p.r, 31) << 11) | (round(p.g, 63) << 5) | round(p.b, 31));
}

inline auto palette(Word a, Word b) {
    const auto p = unpack565(a), q = unpack565(b);
    if (a <= b) return std::array<RGB, 4>{p, q, (p+q)*.5f, {}};
    return std::array<RGB, 4>{p, q, (p*2+q)*(1.f/3), (p+q*2)*(1.f/3)};
}

using Image = std::vector<RGB>;

// Retain distant terrain outside the LAND footprint, including its painted colour.
inline Image original(View bytes) {
    check(dds::Header(bytes) && dds::UnitSize(bytes) == 8 && dds::Load(bytes, 12) == Side &&
          dds::Load(bytes, 16) == Side && bytes.size() >= 128 + Side*Side/2, "expected original BC1 terrain");
    Image image(Side*Side);
    unsigned pos = 128;
    for (int y = 0; y < Side; y += 4) {
        for (int x = 0; x < Side; x += 4, pos += 8) {
            const unsigned ends = dds::Load(bytes, pos), bits = dds::Load(bytes, pos+4);
            const auto colours = palette(Word(ends), Word(ends >> 16));
            for (int i = 0; i < 16; ++i)
                image[(y+i/4)*Side+x+i%4] = colours[(bits >> (2*i)) & 3];
        }
    }
    return image;
}

using Block = std::array<RGB, 16>;

inline RGB farthest(const Block& block, RGB origin) {
    RGB best{};
    float distance = -1;
    for (RGB p : block) {
        float d = (p-origin).squared();
        if (d > distance) {
            best = p;
            distance = d;
        }
    }
    return best;
}

inline void encode(const Block& block, Bytes& bytes) {
    RGB start = farthest(block, block.front());
    Word a = pack565(start), b = pack565(farthest(block, start));
    if (a < b) std::swap(a, b);
    std::uint32_t bits = 0;
    if (a != b) {
        const auto colours = palette(a, b);
        for (unsigned i = 0; i < 16; ++i) {
            float best = (block[i]-colours[0]).squared();
            unsigned index = 0;
            for (unsigned j = 1; j < 4; ++j) {
                float d = (block[i]-colours[j]).squared();
                if (d < best) {
                    index = j;
                    best = d;
                }
            }
            bits |= index << (2*i);
        }
    }
    auto pos = unsigned(bytes.size());
    bytes.resize(pos+8);
    dds::Store(bytes, pos, a | (std::uint32_t(b) << 16));
    dds::Store(bytes, pos+4, bits);
}

inline void downsample(Image& image, int width, bool normals) {
    for (int y = 0; y < width; y += 2) {
        for (int x = 0; x < width; x += 2) {
            int i = y*width+x;
            RGB p = (image[i]+image[i+1]+image[i+width]+image[i+width+1])*.25f;
            constexpr RGB mid{127.5f,127.5f,127.5f};
            if (normals && (p-mid).squared() > 0) p = mid + unit(p-mid)*127.5f;
            image[y/2*(width/2)+x/2] = p;
        }
    }
}

inline Bytes texture(Image& image, bool normals) {
    Bytes out(128);
    out.reserve(699192);
    dds::Store(out, 0, 0x20534444);
    dds::Store(out, 4, 124);
    dds::Store(out, 8, 0xa1007);
    dds::Store(out, 12, Side);
    dds::Store(out, 16, Side);
    dds::Store(out, 20, Side*Side/2);
    dds::Store(out, 28, std::bit_width(unsigned(Side)));
    dds::Store(out, 76, 32);
    dds::Store(out, 80, 4);
    dds::Store(out, 84, dds::kDxt1);
    dds::Store(out, 108, 0x401008);
    for (int w = Side; w; w /= 2) {
        for (int y = 0; y < w; y += 4) {
            for (int x = 0; x < w; x += 4) {
                Block block;
                for (int i = 0; i < 16; ++i)
                    block[i] = image[(y+i/4%w)*w+x+i%4%w];
                encode(block, out);
            }
        }
        if (w > 1) downsample(image, w, normals);
    }
    return out;
}
} // namespace terrain
