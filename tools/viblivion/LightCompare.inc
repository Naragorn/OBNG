// Included only in the private comparison DLL, after LightListIndex.cpp. Six steps with the game's walk, twelve by the
// index, six with the walk. The index is kept up in both, so a change of arm needs no preparation.
namespace obng::plugin {

void LightCompareStep() {
	if (g_mode != li::Mode::Route || !g_log) {
		return;
	}
	static unsigned block = 0, steps = 0;
	static long long start = 0;
	static unsigned long long removes = 0, walked = 0;
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	if (start && ++steps < 6) {
		return;
	}
	const unsigned long long r = g_removes.load(std::memory_order_relaxed), w = g_walked.load(std::memory_order_relaxed);
	if (start) {
		g_log("LightAB %u %lld %lld %d %llu %llu", block, start, now.QuadPart, int(!g_walkArm), r - removes, w - walked);
		++block;
	}
	steps = 0;
	start = now.QuadPart;
	removes = r;
	walked = w;
	g_walkArm = block % 4 == 0 || block % 4 == 3;
}

}  // namespace obng::plugin
