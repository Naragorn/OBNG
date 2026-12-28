#pragma once
#include "Geometry.h"
#include "Texture.h"

namespace trees {
// Horizontal screen axis +Y, vertical axis +Z. Leaves already face the X axis.
struct Camera {
    float extent;
    int side;
    Vertex project(Vertex p) const {
        p.y = (.5f + p.y/extent)*side;
        p.z = (1.f - p.z/extent)*side;
        return p;
    }
};

inline Camera frame(std::span<const Triangle> mesh, float height, int side) {
    check(std::isfinite(height) && height >= 1 && height <= 1e6f, "invalid TREE height");
    float extent = 0;
    for (auto& tri : mesh) {
        for (auto& p : tri.p) {
            for (float v : {p.x,p.y,p.z,p.u,p.v})
                check(std::abs(v) <= 1e6f, "bad vertex");
            extent = std::max({extent, 2*std::abs(p.y), p.z});
        }
    }
    check(extent > 0, "empty tree");
    // Root fixed at bottom centre. A particular seed may exceed BNAM.
    return {std::max(height, extent*1.01f), side};
}

inline float light(Vertex p) {
    // Some original oak branch normals are NaN. Use ambient light for those vertices.
    if (!(std::abs(p.nx) <= 1.01f && std::abs(p.ny) <= 1.01f && std::abs(p.nz) <= 1.01f)) return .8f;
    return std::clamp(.8f + .18f*p.nx - .18f*p.ny + .32f*p.nz, .42f, 1.2f);
}

struct Target {
    Camera camera;
    Pixels pixels;
    std::vector<float> depths;
    explicit Target(Camera view) : camera(view), pixels(view.side*view.side), depths(pixels.size(), -2e6f) {}

    void draw(const Triangle& tri, const Texture& tex, bool foliage) {
        Vertex a = tri.p[0], b = tri.p[1], c = tri.p[2];
        a = camera.project(a);
        b = camera.project(b);
        c = camera.project(c);
        float by = b.y-a.y, bz = b.z-a.z, cy = c.y-a.y, cz = c.z-a.z;
        float det = by*cz-bz*cy;
        if (std::abs(det) < 1e-5f) return;
        float inv = 1.f/det;
        int w = camera.side;
        auto clip = [w](float t) { return int(std::clamp(t, 0.f, float(w))); };
        int left = clip(std::min({a.y,b.y,c.y})), right = clip(std::max({a.y,b.y,c.y})+1);
        int top = clip(std::min({a.z,b.z,c.z})), bottom = clip(std::max({a.z,b.z,c.z})+1);
        float sa = light(a), sb = light(b), sc = light(c);
        for (int j = top; j < bottom; ++j) {
            for (int i = left; i < right; ++i) {
                float y = i+.5f-a.y, z = j+.5f-a.z;
                float r = (y*cz-z*cy)*inv, s = (z*by-y*bz)*inv, t = 1-r-s;
                if (std::min({r,s,t}) < -1e-6f) continue;
                float depth = t*a.x + r*b.x + s*c.x;
                int at = j*w+i;
                if (depth <= depths[at]) continue;
                auto p = tex.sample(t*a.u+r*b.u+s*c.u, t*a.v+r*b.v+s*c.v);
                if (foliage && p.alpha <= 84) continue;
                pixels[at] = {p.rgb*(t*sa+r*sb+s*sc), 255};
                depths[at] = depth;
            }
        }
    }
};

inline void reduce(Pixels& img, int w) {
    for (int y = 0; y < w; y += 2) {
        for (int x = 0; x < w; x += 2) {
            int at = y*w+x;
            RGB sum{};
            float alpha = 0;
            for (int offset : {0, 1, w, w+1}) {
                auto p = img[at+offset];
                sum = sum + p.rgb*p.alpha;
                alpha += p.alpha;
            }
            img[y/2*(w/2)+x/2] = {alpha ? sum*(1.f/alpha) : RGB{}, alpha*.25f};
        }
    }
    img.resize(img.size()/4);
}

// Select the strongest samples at each mip for the same area above the game's
// cutoff. Adjust only crossing values and never feed adjusted alpha to the next mip.
inline Pixels coverage(const Pixels& raw, size_t count) {
    std::array<size_t, 256> bins{};
    auto bin = [](float a) { return a > 0 ? std::max(1, int(a+.5f)) : 0; };
    for (const auto& p : raw) ++bins[bin(p.alpha)];
    int cut = 255;
    while (cut > 1 && bins[cut] < count) count -= bins[cut--];
    Pixels result = raw;
    for (auto& p : result) {
        int b = bin(p.alpha);
        bool show = b > cut;
        if (b == cut && count) { show = true; --count; }
        p.alpha = show ? std::max(p.alpha, 110.f) : std::min(p.alpha, 72.f);
    }
    return result;
}

inline Bytes encodeTree(Pixels& pixels, int side) {
    Bytes out(128);
    out.reserve(128+side*side*4/3+64);
    dds::Store(out, 0, 0x20534444);
    dds::Store(out, 4, 124);
    dds::Store(out, 8, 0xa1007);
    dds::Store(out, 12, side);
    dds::Store(out, 16, side);
    dds::Store(out, 20, side*side);
    dds::Store(out, 28, std::bit_width(unsigned(side)));
    dds::Store(out, 76, 32);
    dds::Store(out, 80, 4);
    dds::Store(out, 84, dds::kDxt5);
    dds::Store(out, 108, 0x401008);
    auto area = std::count_if(pixels.begin(), pixels.end(), [](Pixel p) { return p.alpha > 84; });
    check(area > 0 && area < side*side, "missing silhouette");
    for (int w = side; w; w /= 2) {
        auto level = coverage(pixels, std::lround(double(area)*w*w/(side*side)));
        for (int y = 0; y < w; y += 4)
            for (int x = 0; x < w; x += 4)
                block(&level[y*w+x], w, out);
        if (w > 1) reduce(pixels, w);
    }
    return out;
}
}
