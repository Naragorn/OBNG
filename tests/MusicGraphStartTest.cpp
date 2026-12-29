#include "Check.h"
#include "engine/sound/MusicGraphStart.h"

#include <cstdint>
#include <initializer_list>
#include <limits>

namespace {
namespace ma = obng::engine::sound::music_async;

bool Exhaustive() {
    using Result = std::int32_t;
    constexpr Result low = std::numeric_limits<Result>::min();
    constexpr Result high = std::numeric_limits<Result>::max();
    for (unsigned flags = 0; flags < 128; ++flags) {
        const ma::GraphRequest request{!(flags & 1), !!(flags & 2), !(flags & 4), !(flags & 8), !(flags & 16)};
        const bool available = !(flags & 32);
        const bool enough = !(flags & 64);
        for (const Result result : {low, -1, 0, 1, high}) {
            unsigned allocations = 0, forwarded = 0;
            const auto create = [&] { ++allocations; return enough; };
            const auto fallback = [&] { ++forwarded; return result; };
            const Result actual = ma::CreateGraph(request, available, create, fallback);
            if (allocations != ((flags & 63) == 0) || forwarded != (flags != 0)) return false;
            if (actual != (flags == 0 ? 0 : result)) return false;
        }
    }
    return true;
}
}  // namespace

int main() {
    Section("Music worker startup");
    Check(ma::MayPublish(0) && ma::MayPublish(1), "S_OK and S_FALSE allow the worker queue");
    Check(!ma::MayPublish(-1) && !ma::MayPublish(INT32_MIN), "failed COM startup never enables the queue");
    Check(Exhaustive(), "all 640 request, readiness, allocation and original result combinations");
    return Failures();
}
