#pragma once
// Private Main.cpp adapter. Keep the two eye draws, original camera restore,
// eye submission and mirror in the same order on their original thread.
#include <cstdio>
#include <thread>

static SettingT<INISettingCollection> s_releaseAfterEyes("bBenchStereoRelease:VR", false);

static void BenchDrawStereo(Main* main) {
    if (!vr::DrawFrame(main)) return;
    if (!s_releaseAfterEyes.uValue.b || !g_bRtStarted ||
        std::this_thread::get_id() != g_kRtThreadId || g_bRtReleased) return;

    // We are still on the worker that owns this swap. The normal desktop
    // release freezes the world snapshot and wakes main. Do not mark the
    // worker idle here. The original sync still protects the next swap.
    static bool reported = false;
    if (!reported) {
        std::fprintf(stderr, "Bench: stereo release after both eyes\n");
        reported = true;
    }
    RenderThreadRelease();
}
