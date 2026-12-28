#include "Billboard.h"
#include <limits>

using namespace trees;
namespace {
template<class F> void rejects(F run) {
    try { run(); } catch (const std::runtime_error&) { return; }
    throw std::runtime_error("expected rejection");
}

Texture input(unsigned code) {
    Bytes data(144);
    dds::Store(data, 0, 0x20534444);
    dds::Store(data, 4, 124);
    dds::Store(data, 8, 0x81007);
    dds::Store(data, 12, 4);
    dds::Store(data, 16, 4);
    dds::Store(data, 76, 32);
    dds::Store(data, 80, 4);
    dds::Store(data, 84, code);
    dds::Store(data, 108, 0x1000);
    if (code == dds::kDxt1) {
        dds::Store(data, 128, 0xffff0000);
        dds::Store(data, 132, 7);
    } else {
        dds::Store(data, 128, code == dds::kDxt3 ? 0x0f : 0x3e140a);
        dds::Store(data, 136, 0x001f);
    }
    return Texture(data);
}

void textures() {
    auto bc1 = input(dds::kDxt1);
    check(!bc1.sample(0,0).alpha && bc1.sample(-.75f,1).rgb.r == 255, "BC1 alpha or repeat");
    auto bc2 = input(dds::kDxt3);
    check(bc2.pixels[0].alpha == 255 && !bc2.pixels[1].alpha, "DXT3 alpha");
    auto bc3 = input(dds::kDxt5);
    check(!bc3.pixels[0].alpha && bc3.pixels[1].alpha == 255, "DXT5 special endpoints");
    rejects([] { input(0); });
    rejects([] { Texture image(Bytes(128)); });
    Pixels pixels(16);
    for (int i = 0; i < 16; ++i) pixels[i] = {{0,255,0}, i % 2 ? 85.f : 84.f};
    Bytes data;
    block(pixels.data(),4,data);
    decode(pixels.data(),4,data,0,dds::kDxt5);
    for (int i = 0; i < 16; ++i)
        check((pixels[i].alpha > 84) == bool(i%2) && pixels[i].rgb.g > 254.99f, "BC3 cutoff");
    Pixels patch(4);
    patch[1] = {{20,40,60}, 255};
    reduce(patch,2);
    check(patch.front().alpha == 63.75f && std::abs(patch.front().rgb.g-40) < 1e-4f, "premultiplied filtering");
}

void visibility() {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    Triangle tri{{{1,-2,0,0,0,nan,nan,nan},{1,2,0,0,0,0,0,0},{1,0,4,0,0,0,0,0}}};
    Target view(frame({&tri,1}, 8, 32));
    auto leaf = input(dds::kDxt3);
    view.draw(tri, leaf, true);
    auto centre = 24*32+16;
    check(view.depths[centre] == 1 && std::abs(view.pixels[centre].rgb.b-204) < 1e-4f, "ambient normal fallback");
    for (auto& v : tri.p) v.x = -1;
    view.draw(tri, leaf, true);
    check(view.depths[centre] == 1, "occluded leaf");
    for (auto& v : tri.p) { v.x = 2; v.u = .25f; }
    view.draw(tri, leaf, true);
    check(view.depths[centre] == 1, "transparent leaf");
    view.draw(tri, leaf, false);
    check(view.depths[centre] == 2, "solid bark");
    rejects([&] { frame({&tri,1}, 0, 64); });
    tri.p[0].y = nan;
    rejects([&] { frame({&tri,1}, 256, 64); });
}
}

int main() {
    textures();
    visibility();
}
