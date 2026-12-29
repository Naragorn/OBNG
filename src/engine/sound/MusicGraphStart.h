#pragma once

#include <cstdint>

namespace obng::engine::sound::music_async {

// Only a successful COM initialization may publish the queue. A missed
// worker start, including a request before initialization, is synchronous.
constexpr bool MayPublish(std::int32_t result) { return result >= 0; }

struct GraphRequest {
    bool output;
    bool aggregated;
    bool inProcess;
    bool filterGraph;
    bool builder;
};

constexpr bool Supported(const GraphRequest& request) {
    return request.output && !request.aggregated && request.inProcess &&
           request.filterGraph && request.builder;
}

// The port owns COM pointers and allocation. Keep the original result
// unchanged on every refusal, even if constructing the stand-in fails.
template<class Allocate, class Original>
std::int32_t CreateGraph(const GraphRequest& request, bool ready, Allocate allocate, Original original) {
    if (ready && Supported(request) && allocate()) return 0;
    return original();
}
}  // namespace obng::engine::sound::music_async
