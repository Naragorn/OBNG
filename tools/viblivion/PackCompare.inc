// Included only in the private comparison DLL, after FastVolatilePack.cpp.
namespace obng::plugin {

void PackCompareStep() {
	if (g_mode != Mode::Route || !g_log) {
		return;
	}
	static unsigned block = 0, steps = 0;
	static long long start = 0, warm = 0;
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	if (!start) {
		if (!g_layouts) {
			return;
		}
	} else {
		if (++steps == 1) {
			warm = now.QuadPart;
		}
		if (steps < 12) {
			return;
		}
		g_log("PackAB %u %lld %lld %lld %d %lld", block, start, warm, now.QuadPart, int(g_layouts), g_equivalent);
		++block;
	}
	steps = 0;
	start = now.QuadPart;
	InterlockedExchange64(&g_equivalent, 0);
	g_layouts = block % 4 == 1 || block % 4 == 2;
}

}  // namespace obng::plugin
