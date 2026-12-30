#include "Check.h"
#include "../src/engine/scene/AttachWorldLogic.h"
#include <limits>
#include <vector>

namespace aw = obng::engine::scene::attach_world;
using aw::Handle;
using aw::Kind;
using aw::Transform;
using aw::Word;

namespace {
struct Fake {
    struct Node {
        Kind kind{Kind::GeometryPlain};
        Handle slots[4]{};
        Word count{};
        float radius{}, world{};
        bool collision{}, refuse{};
    } nodes[8];
    std::vector<Word> log;
    bool mutate{}, wrong{};
    Kind KindOf(Handle h) const { return nodes[h].kind; }
    bool Collision(Handle h) const { return nodes[h].collision; }
    bool ComposeWorld(Handle h, Transform& out) {
        out = {};
        out.scale = static_cast<float>(h);
        return !nodes[h].refuse;
    }
    void WriteWorld(Handle h, const Transform& world) {
        log.push_back(10+h);
        nodes[h].world = world.scale;
    }
    Transform ReadWorld(Handle h) const {
        Transform v{};
        v.scale = nodes[h].world;
        return v;
    }
    void NativeWorld(Handle h) {
        log.push_back(20+h);
        nodes[h].world = static_cast<float>(h) + float(wrong);
    }
    void UpdateDownwardOriginal(Handle h, float time, bool flag) {
        Check(!time && !flag, "no controller or time change");
        log.push_back(30+h);
        if (mutate) {
            nodes[1].slots[2] = 4;
            nodes[1].count = 3;
        }
    }
    void UpdateWorldBound(Handle h) { log.push_back(40+h); }
    void SetBoundRadius(Handle h, float r) { nodes[h].radius = r; }
    float BoundRadius(Handle h) const { return nodes[h].radius; }
    Word SlotCount(Handle h) const { return nodes[h].count; }
    Handle ChildAt(Handle h, Word i) const { return nodes[h].slots[i]; }
    void CopyBound(Handle h, Handle child) {
        log.push_back(50+child);
        nodes[h].radius = nodes[child].radius;
    }
    void MergeBound(Handle h, Handle child) {
        log.push_back(60+child);
        nodes[h].radius += nodes[child].radius;
    }
};

Fake Scene() {
    Fake s{};
    s.nodes[1] = {Kind::Node, {2, 0, 3, 4}, 4, 17};
    s.nodes[2].radius = 3;
    s.nodes[3].collision = true;
    s.nodes[3].radius = -0.0f;
    s.nodes[4].refuse = true;
    s.nodes[4].radius = 2;
    return s;
}

void Traversal() {
    auto s = Scene();
    aw::Totals t;
    aw::Down<false>(s,1,0,t);
    Check((s.log == std::vector<Word>{11,12,42,52,23,43,24,44,64}), "order with null, zero, collision and fallback");
    Check(s.nodes[1].radius == 5 && t.composed == 2 && t.collisions == 1 && t.fallback == 1, "immediate bounds");
    auto c = Scene();
    aw::Totals proof;
    aw::Down<true>(c,1,0,proof);
    Check((c.log == std::vector<Word>{21,22,42,52,23,43,24,44,64}) && !proof.mismatches, "compare runs each side effect once");
    c.wrong = true;
    aw::Down<true>(c,1,0,proof);
    Check(proof.mismatches == 2 && c.nodes[1].world == 2, "record mismatches and retain original output");

    auto m = Scene();
    m.nodes[2].kind = Kind::Other;
    m.mutate = true;
    aw::Down<false>(m,1,0,t);
    Check((m.log == std::vector<Word>{11,32,52,24,44,64}), "respect override and reload count and slots");
    m.log.clear();
    aw::Down<false>(m,1,aw::kDepthLimit,t);
    Check((m.log == std::vector<Word>{31}), "deep tree returns to original");
}

void Inputs() {
    Transform t{};
    t.scale = -0.0f;
    t.rot[3] = 0x1p32f;
    t.pos[2] = -0x1p-32f;
    Check(aw::Safe(t), "both endpoints, zeros and signs accepted");
    for (float v : {0x1p-33f, -0x1p33f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}) {
        t.scale = v;
        Check(!aw::Safe(t), "unsafe transform falls back");
    }
    Check(!aw::Nonzero(-0.0f) && aw::Nonzero(std::bit_cast<float>(1u)) &&
          aw::Nonzero(std::numeric_limits<float>::quiet_NaN()), "radius comparison independent of DAZ");
    Check(!aw::Supported(0x037f,0x1f80) && !aw::Supported(0x007e,0x1f80) &&
          !aw::Supported(0x007f,0x1f00), "extended precision and unmasked exceptions refuse");
    for (Word rc = 0; rc < 4; ++rc) {
        auto word = 0x7fu | (rc << 10);
        Check(aw::Supported(word,0x9fc0) && aw::Rounding(word,0xffc0) == (0x9fc0u | (rc << 13)), "copy only rounding bits");
    }
}
}  // namespace

int main() {
    Section("Synchronous cell attachment");
    Traversal();
    Inputs();
    return Failures();
}
