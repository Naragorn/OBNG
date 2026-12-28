#include "Land.h"

namespace {
using namespace terrain;

template<class F> void refuses(F run) {
    try {
        run();
    } catch (const std::runtime_error&) {
        return;
    }
    throw std::runtime_error("expected invalid data rejection");
}

void paintTest() {
    Cell cell;
    for (int i = 0; i < 1089; ++i) cell.z[i] = 128.f*(i%33-i/33);
    Bytes vertex(3267, 255);
    for (int i = 0; i < 1089; ++i) vertex[3*i] = 128;
    cell.colours = vertex;
    Writer layer;
    for (int i = 0; i < 289; ++i) {
        layer.word(i);
        layer.put(.25f);
    }
    cell.quads[0].base = {255,0,0};
    cell.quads[0].layer({0,0,255}, {layer.data});
    cell.quads[3].base = {0,255,0};
    Image diffuse(Side*Side), normal(Side*Side);
    cell.paint(diffuse, normal, 32, 64);
    const int first = 64*Side+32;
    auto c = diffuse[first], n = normal[first];
    check(std::abs(c.r-96) < .01f && c.g == 0 && std::abs(c.b-63.75f) < .01f, "layer mix");
    check(std::abs(diffuse[first+16*Side+16].g-255) < .01f, "quadrant order");
    check(n.r < 55 && n.g > 200 && n.g == n.b, "slope normal");
    auto input = [&](int pos, float alpha) {
        Writer w;
        w.word(pos);
        w.put(alpha);
        cell.quads[2].layer({255,0,0}, {w.data});
    };
    input(288, 1.00321f);
    check(cell.quads[2].weight[288] == 1, "round-off clamp");
    refuses([&]{ input(289, 0); });
    refuses([&]{ input(0, 1.01f); });
    refuses([&]{ input(0, NAN); });
}

void meshTest() {
    Heights heights{};
    Centres centres;
    centres.fill(INFINITY);
    centres[0] = 192;
    centres[Rows] = -193;
    auto result = mesh(heights, centres, -32, 64);
    check(geometry(result).count == Surface+4*Width+1, "wrong subdivision threshold");
    check(originalMesh(result) == heights, "flat stock raster");
    centres.fill(1024);
    refuses([&]{ mesh(heights, centres, 0, 0); });
    heights[0] = -INFINITY;
    refuses([&]{ mesh(heights, centres, 0, 0); });
}

void textureTest() {
    Image image(Side*Side, RGB{255,0,0});
    auto data = texture(image, false);
    check(data.size() == 699192 && dds::Load(data, 28) == 11, "mip count");
    check(original(data)[0].r == 255, "BC1 round trip");
    for (unsigned w = Side, pos = 128; w; w /= 2) {
        check(dds::Load(data, pos) == 0xf800f800 && dds::Load(data, pos+4) == 0, "red BC1 level");
        pos += dds::LevelSize(8, w, w);
    }
    data.resize(128);
    refuses([&]{ original(data); });
}
} // namespace

int main() {
    paintTest();
    meshTest();
    textureTest();
}
