// Exercise the exact adapter with deterministic callbacks and no graphics API.
#include <array>
#include <cstdlib>
#include <thread>

struct Main {
    std::array<unsigned, 2> eyes{};
    unsigned camera = 42;
    unsigned submitted = 0;
    bool complete = true;
};
struct INISettingCollection {};
template<class> struct SettingT {
    struct { bool b; } uValue;
    SettingT(const char*, bool b) : uValue{b} {}
};

static bool g_bRtStarted, g_bRtReleased;
static std::thread::id g_kRtThreadId;
static Main* current;
static int releases;

namespace vr {
bool DrawFrame(Main* app) {
    if (!app->complete) return false;
    const auto saved = app->camera;
    for (unsigned i = 0; i != 2; ++i) app->eyes[i] = app->camera = 10+i;
    app->camera = saved;
    ++app->submitted;
    return true;
}
}

static void RenderThreadRelease() {
    if (current->camera != 42 || current->eyes[0] != 10 || current->eyes[1] != 11 ||
        current->submitted != 1 || g_bRtReleased) std::abort();
    g_bRtReleased = true;
    ++releases;
}

#include "BenchStereoRelease.h"

int main() {
    if (s_releaseAfterEyes.uValue.b) return 1;
    for (unsigned mask = 0; mask < 32; ++mask) {
        Main expected, actual;
        current = &actual;
        s_releaseAfterEyes.uValue.b = mask & 1;
        g_bRtStarted = mask & 2;
        g_kRtThreadId = (mask & 4) ? std::this_thread::get_id() : std::thread::id{};
        g_bRtReleased = mask & 8;
        actual.complete = expected.complete = mask & 16;
        releases = 0;
        vr::DrawFrame(&expected);
        BenchDrawStereo(&actual);
        if (expected.eyes != actual.eyes || expected.camera != actual.camera ||
            expected.submitted != actual.submitted) return 2;
        if (releases != (mask == 23)) return 3;
    }
}
