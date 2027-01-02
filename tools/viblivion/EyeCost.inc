// Thread CPU and elapsed time on the producer of the two world draws.
// No per-frame file writes or Vulkan queries. One producer owns this map.
#include "MvEye.h"
namespace eye_cost {
static BenchRecord* rows;
bool enabled;
void init() {
    if (!rows) rows = BenchOpen("eye-work.bin");
    enabled = true;
}

static uint64_t stamp(clockid_t clock) {
    timespec t{};
    if (clock_gettime(clock,&t)) std::abort();
    return uint64_t(t.tv_sec)*1000000000+t.tv_nsec;
}

void mark(int eye,int stage) {
    const auto index = rows[0].value+1;
    if (index >= 131072) std::abort();
    rows[index] = {stamp(CLOCK_MONOTONIC),int64_t(stamp(CLOCK_THREAD_CPUTIME_ID)),eye,stage};
    rows[0].value = index;
}

void section(const char* name) {
    if (mv_eye::current<0) return;
    if (!std::strcmp(name,"water")) mark(mv_eye::current,1);
    else if (!std::strcmp(name,"offscreen")) mark(mv_eye::current,2);
    else if (!std::strcmp(name,"scene")) mark(mv_eye::current,3);
    else if (!std::strcmp(name,"post")) mark(mv_eye::current,4);
}
} // namespace eye_cost
