#include "Check.h"
#include "../src/engine/render/TerrainLayerLogic.h"
#include <bit>
#include <cstring>
#include <initializer_list>
#include <limits>

namespace t = obng::engine::render::terrain_layer;
using t::Word;
using t::Index;

static void Strip(Index* dst) {
    // Sixteen rows. Insert degenerate restarts and pad the remaining tail.
    Word n = 0;
    for (Word y = 0; y + 1 < t::kSide; ++y) {
        if (y) {
            dst[n] = dst[n-1];
            ++n;
            dst[n++] = static_cast<Index>(y * t::kSide);
        }
        for (Word x = 0; x < t::kSide; ++x) {
            dst[n++] = static_cast<Index>(y * t::kSide + x);
            dst[n++] = static_cast<Index>((y+1) * t::kSide + x);
        }
    }
    while (n < t::kStrip + 2) dst[n++] = t::kVertices-1;
}

static bool Compare(const Index* strip, const float* weights) {
    t::Block block;
    if (!t::Prepare(strip, t::kStrip, weights, block)) return false;
    for (Word mask = 1; mask < 256; ++mask) {
        t::Triangle result[t::kFaces];
        const Word count = t::Select(block, static_cast<t::Mask>(mask), result);
        Word next = 0;
        for (Word i = 0; i < t::kStrip; ++i) {
            const Index a = strip[i], b = strip[i+1], c = strip[i+2];
            if (a == b || b == c || a == c) continue;
            bool visible = false;
            for (Word j = 0; j < 3; ++j)
                for (Word k = 0; k < t::kLayers; ++k)
                    if ((mask & (1u << k)) && weights[t::kLayers*strip[i+j]+k] > 0) visible = true;
            if (!visible) continue;
            if (next == count) return false;
            const auto face = result[next++];
            if (face.a != strip[i+i%2] || face.b != strip[i+1-i%2] || face.c != c) return false;
        }
        if (next != count) return false;
    }
    return true;
}

static void Streams() {
    t::Stream s{2, {0xff, 0x00, 0xcc}, 4, 16, 4624, 32, 3, 0};
    Check(s.IsWeight(0) && !s.IsWeight(1), "ignore padding, keep the first offset");
    s.offset = 16;
    Check(!s.IsWeight(0) && s.IsWeight(1), "second float4 shares the interleaved buffer");
    s.flag = 3;
    Check(!s.IsWeight(1), "different flag");
    s.flag = 2;
    for (auto field : {&s.components, &s.size, &s.bytes, &s.stride, &s.block, &s.offset}) {
        ++*field;
        Check(!s.IsWeight(1), "foreign stream layout");
        --*field;
    }
}

int main() {
    Streams();
    Section("Landscape overlay triangle coverage");
    Index strip[t::kStrip+2];
    Strip(strip);
    float constants[t::kLayers]{};
    Check(t::Channel(constants) == t::kLayers, "no active layer");
    for (Word i = 0; i < t::kLayers; ++i) {
        constants[i] = 1;
        Check(t::Channel(constants) == i, "single exact channel across either register");
        constants[i] = -0.0f;
    }
    constants[0] = constants[7] = 1;
    Check(t::Channel(constants) == t::kLayers, "combined layers are outside this route");
    constants[7] = std::bit_cast<float>(1u);
    Check(t::Channel(constants) == t::kLayers, "reject even tiny extra components");
    float weights[t::kVertices*t::kLayers]{};
    t::Triangle triangles[t::kFaces];
    t::Block block;
    Check(t::Prepare(strip,t::kStrip,weights,block) && !t::Select(block,255,triangles),
          "fully transparent overlay");
    for (Word i = 0; i < t::kVertices; ++i) {
        weights[i*8+i%8] = 0.125f;
        weights[i*8+((i*3+2)%8)] = 1;
    }
    Check(Compare(strip,weights), "all masks preserve ordered corners including restarts and strip parity");
    t::Mask masks[t::kVertices];
    weights[1] = -0.0f;
    weights[7] = std::bit_cast<float>(1u);
    Check(t::VertexMasks(weights,masks) && (masks[0]&130)==128, "signed zero is empty, the smallest positive weight survives");
    for (float invalid : {-0.01f, 1.001f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}) {
        weights[t::kVertices*8-1] = invalid;
        Check(!t::Prepare(strip,t::kStrip,weights,block), "invalid last share refuses the block");
    }
    weights[t::kVertices*8-1] = 1;
    Check(!t::Prepare(nullptr,t::kStrip,weights,block) && !t::Prepare(strip,t::kStrip,nullptr,block) &&
          !t::Prepare(strip,t::kStrip-1,weights,block), "missing streams or wrong strip length");
    strip[t::kStrip+1] = t::kVertices;
    Check(!t::Prepare(strip,t::kStrip,weights,block), "bad index even in the degenerate tail");
    strip[t::kStrip+1] = 1;
    strip[t::kStrip] = 2;
    Check(!t::Prepare(strip,t::kStrip,weights,block), "extra face");
    std::memset(strip, 0, sizeof(strip));
    Check(!t::Prepare(strip,t::kStrip,weights,block), "missing faces");
    return Failures();
}
