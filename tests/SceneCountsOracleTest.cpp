// Read the same fields as the original debug display. Verify both reset
// branches in a private copy of Steam 1.2.0416. No D3D device is required.
#include "Check.h"
#include "ExeImage.h"
#include "engine/diagnostics/ImageSpan.h"
#include "../tools/bench/frames/SceneCounts.h"

#include <array>
#include <cstdio>
#include <string>

namespace {
namespace scene = obng::bench::scene;
namespace image = obng::tests::exe_image;
using H = scene::Handle;
using Getter = void(__cdecl*)(H*, H*, H*, H*, H*, H*, H*, H*, H*, H*, H*);

bool Same(std::array<H, 4> expected) {
    std::array<H, 11> fields{};
    // GetAccumulatorStats in XINISetting.cpp and the display read at
    // 0x004048B0. The second output is a different counter.
    reinterpret_cast<Getter>(0x004048B0)(
        &fields[0], &fields[1], &fields[2], &fields[3], &fields[4], &fields[5],
        &fields[6], &fields[7], &fields[8], &fields[9], &fields[10]);
    const auto sample = scene::Snapshot([](H h) { return *reinterpret_cast<volatile H*>(h); });
    return expected[0] == fields[0] && fields[0] == sample.objects &&
           expected[1] == fields[2] && fields[2] == sample.triangles &&
           expected[2] == fields[3] && fields[3] == sample.batches &&
           expected[3] == fields[4] && fields[4] == sample.passTriangles;
}

bool BothPaths() {
    for (H mode : {0, 1}) {
        *reinterpret_cast<volatile scene::Byte*>(0x00B42CDB) = mode;
        *reinterpret_cast<volatile H*>(scene::kObjects) = 153;
        *reinterpret_cast<volatile H*>(scene::kTriangles) = 0xFFFFFFFFu;
        *reinterpret_cast<volatile H*>(scene::kBatches) = 2541;
        *reinterpret_cast<volatile H*>(scene::kPassTriangles) = 0x80000000u;
        if (!Same({153, 0xFFFFFFFFu, 2541, 0x80000000u})) return false;
        reinterpret_cast<void(__cdecl*)()>(0x007A99A0)();
        if (!Same({0, 0, 0, 0})) return false;
    }
    return true;
}

bool Guards() {
    for (H blocked : {0x0040D4F3, 0x007A99A0}) {
        const auto verify = [blocked](H h, const scene::Byte* expected, std::size_t n) {
            return h != blocked && image::BytesAre(h, expected, n);
        };
        if (scene::Supported(verify)) return false;
    }
    return true;
}
}  // namespace

int main() {
    std::string file;
    if (!image::Map(&file)) {
        std::puts("SKIP: need the stock EXE via OBNG_ORACLE_EXE");
        return 77;
    }
    using obng::engine::diagnostics::MatchesImage;
    if (!scene::Supported(image::BytesAre) ||
        !MatchesImage(0x004048B0, 0x00404931, 0xEA3B5835u) ||
        !MatchesImage(0x007A99A0, 0x007A99E2, 0xAE612530u)) {
        std::puts("FAIL: unexpected accumulator getter, reset or call site");
        return 1;
    }
    Section("Classic frame observer and the shader accumulator");
    Check(Guards(), "reject a changed reset or a changed Swap call");
    Check(BothPaths(), "all four fields match the stock getter before and after either reset");
    return Failures();
}
