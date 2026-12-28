#pragma once

#include "Mesh.h"

namespace terrain {
struct Cursor {
    View data;
    View take(std::size_t n) {
        check(n <= data.size(), "short tile input");
        auto part = data.first(n);
        data = data.subspan(n);
        return part;
    }
    template<class T> T get() {
        T v;
        std::memcpy(&v, take(sizeof(v)).data(), sizeof(v));
        return v;
    }
    View blob() { return take(get<std::uint32_t>()); }
};

inline RGB rgb(View bytes) {
    return {float(bytes[0]), float(bytes[1]), float(bytes[2])};
}

struct Quadrant {
    RGB base{};
    std::array<RGB, 289> tint{};
    std::array<float, 289> weight{};

    void layer(RGB colour, Cursor pixels) {
        while (!pixels.data.empty()) {
            auto i = pixels.get<Word>();
            pixels.take(2);
            float alpha = pixels.get<float>();
            // Some painted layers overshoot full coverage by less than one 8-bit colour step.
            check(i < 289 && alpha >= 0 && alpha <= 1.f + 1.f/255, "invalid LAND opacity");
            alpha = std::min(alpha, 1.f);
            tint[i] = tint[i]+colour*alpha;
            weight[i] += alpha;
        }
    }

    RGB shade(int i) const {
        return weight[i] > 1 ? tint[i]*(1.f/weight[i]) : tint[i]+base*(1-weight[i]);
    }
};

struct Cell {
    std::array<float, 1089> z{};
    Quadrant quads[4]{};
    View colours;

    void heights(Cursor input) {
        check(input.data.size() == 1096, "bad VHGT size");
        float origin = input.get<float>();
        check(std::abs(origin) <= 100000.f, "invalid VHGT origin");
        for (int i = 0; i < 1089; ++i) {
            if (i && i%33 == 0) origin = z[i-33]/8;
            origin += input.get<std::int8_t>();
            z[i] = origin*8;
        }
        for (float& h : z) h = std::nearbyint(h/8)*8;
    }

    void read(Cursor input, RGB fallback) {
        for (auto& q : quads) q.base = fallback;
        bool found = false;
        int layer = -1;
        RGB colour{};
        while (!input.data.empty()) {
            auto tag = input.get<std::array<char,4>>();
            std::string_view key(tag.data(), 4);
            auto value = input.take(input.get<Word>());
            if (key == "VHGT") {
                check(!found, "duplicate VHGT");
                heights({value});
                found = true;
            } else if (key == "VCLR") {
                check(value.size() == 3267, "bad VCLR size");
                colours = value;
            } else if (key == "BTXT" || key == "ATXT") {
                check(value.size() == 4 && value[3] < 4, "bad quadrant");
                if (key == "BTXT") quads[value[3]].base = rgb(value);
                else {
                    layer = value[3];
                    colour = rgb(value);
                }
            } else if (key == "VTXT") {
                check(layer >= 0, "orphan VTXT");
                quads[layer].layer(colour, {value});
                layer = -1;
            } else check(key == "DATA", "unexpected tile field");
        }
        check(found, "missing VHGT");
    }

    RGB vertex(const Quadrant& q, int i, int j) const {
        RGB p = q.shade(i);
        if (colours.empty()) return p;
        auto c = rgb(colours.subspan(3*j, 3));
        return RGB{p.r*c.r, p.g*c.g, p.b*c.b}*(1.f/255);
    }

    void paint(Image& diffuse, Image& normals, int ox, int oy) const {
        for (int k = 0; k < 4; ++k) {
            const int dx = k%2*16, dy = k/2*16;
            RGB pixels[289];
            for (int i = 0; i < 289; ++i)
                pixels[i] = vertex(quads[k], i, (dy+i/17)*33+dx+i%17);
            for (int y = 0; y < 16; ++y) {
                for (int x = 0; x < 16; ++x) {
                    const int j = (dy+y)*33+dx+x, i = y*17+x;
                    const int at = (oy+dy+y)*Side+ox+dx+x;
                    diffuse[at] = (pixels[i]+pixels[i+1]+pixels[i+17]+pixels[i+18])*.25f;
                    // One texel per square. Differentiate the bilinear surface at its centre.
                    RGB n{z[j]-z[j+1]+z[j+33]-z[j+34], z[j]-z[j+33]+z[j+1]-z[j+34], 256};
                    normals[at] = RGB{127.5f,127.5f,127.5f}+unit(n)*127.5f;
                }
            }
        }
    }
};

inline void apply(const Cell& cell, Heights& heights, int ox, int oy) {
    for (int y = 0; y <= 32; y += Step) {
        for (int x = 0; x <= 32; x += Step) {
            if (ox+x < 0 || oy+y < 0 || ox+x > Side || oy+y > Side) continue;
            heights[(oy+y)/Step*Width+(ox+x)/Step] = cell.z[y*33+x];
        }
    }
}
} // namespace terrain
