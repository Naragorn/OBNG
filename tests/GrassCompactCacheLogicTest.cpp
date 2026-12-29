#include "Check.h"
#include "../src/engine/render/GrassCompactCacheLogic.h"

namespace gc = obng::engine::render::grass_compact;
using gc::Register;
using gc::Word;

static bool CheckCollisions() {
    static gc::Cache cache;
    Register c[20+gc::gt::kCapacity]{};
    c[2][0] = c[2][1] = c[2][2] = 1;
    c[5][2] = 7000;
    c[5][3] = 1000;
    c[9][0] = 1;
    c[12][3] = 100;
    const gc::gt::Shape mesh{40,20,110};
    for (Word i = 1; i < gc::gt::kCapacity; ++i) {
        c[20+i][0] = i%2 ? 3000.0f : 0.0f;
        const Word count = (i+1) * 20;
        gc::Decision fresh;
        fresh.Calculate(count, mesh, c);
        for (Word j = 0; j < 2; ++j) {
            bool hit{};
            const auto* cached = cache.FindOrBuild(count, mesh, c, hit);
            if (!cached || hit != (j == 1) || !cached->Same(fresh)) return false;
        }
    }
    return true;
}

int main() {
    Section("Exact grass decisions, including both eyes and forced set collisions");
    static gc::Cache cache;
    Register c[20+gc::gt::kCapacity]{};
    c[2][0] = c[2][1] = c[2][2] = 1;
    c[5][2] = 7000;
    c[5][3] = 1000;
    c[9][0] = 1;
    c[12][3] = 100;
    c[23][0] = 3000;
    gc::gt::Shape mesh{30,10,110};
    auto find = [&](bool expectHit) {
        bool hit{};
        const auto* result = cache.FindOrBuild(80, mesh, c, hit);
        gc::Decision fresh;
        fresh.Calculate(80, mesh, c);
        return result && hit == expectHit && result->Same(fresh);
    };
    Check(find(false) && find(true), "repeat the full decision including shifted constants");
    c[4][3] = 12;
    Check(find(true), "wind phase is covered by the same worst-case bound");
    c[9][3] = 1e-5f;
    Check(find(true), "small translations share a conservative bound");
    c[9][3] = 8;
    Check(find(false), "next translation cell misses");
    c[9][3] = 0;
    c[9][1] = 1e-5f;
    Check(find(false), "a small orientation change always misses");
    c[9][1] = 0;
    c[9][3] = 0;
    Check(find(true), "the previous eye can still match");
    c[20][0] = 289;
    Check(find(false), "edge at the exact clip threshold");
    c[9][3] = 1;
    Check(find(false) && find(true), "same cell, but exact endpoint trimming changed");
    c[20][0] = 0;
    c[9][3] = 0;
    c[27][1] = 0.25f;
    Check(find(false), "last position participates despite the same hash");
    c[4][2] = 4;
    Check(find(false), "wind amplitude changes");
    c[5][2] = 6000;
    Check(find(false), "fade reach changes");
    mesh.extent = 90;
    Check(find(false), "different mesh bounds cannot alias");
    bool hit = true;
    c[4][3] = INFINITY;
    Check(!cache.FindOrBuild(80, mesh, c, hit) && !hit, "validate phase even on a potential hit");
    c[4][3] = 0;
    c[2][1] = 2;
    Check(!cache.FindOrBuild(80, mesh, c, hit) && !hit, "unsupported scale refuses");
    Check(!cache.FindOrBuild(81, mesh, c, hit) && !cache.FindOrBuild(2290, mesh, c, hit) &&
          !cache.FindOrBuild(80, mesh, nullptr, hit), "invalid ranges and null constants refuse");
    Check(CheckCollisions(), "new length, wraparound and immediate reuse for every batch size");
    return Failures();
}
