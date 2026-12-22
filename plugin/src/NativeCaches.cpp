#include "NativeCaches.h"
#include <windows.h>

namespace obng::plugin {
namespace {
LogFn g_log;
bool g_havok, g_join;
}

void InstallNativeCaches(const char* ini, LogFn log) {
	if (!ini || g_log) return;
	g_log = log;
	auto mode = [&](const char* name) -> UInt32 {
		const auto m = GetPrivateProfileIntA("Route", name, 0, ini);
		return m <= 2 ? m : 0;
	};
	const auto children = mode("EnableChildIndex"), havok = mode("HavokStripCache"), join = mode("StripJoin");
	const bool measure = GetPrivateProfileIntA("Probe", "NativeLoadTiming", 0, ini) == 1;
	if (children || measure)
		log("EnableChildIndex: mode %u, %s", children, native::InstallChildren(children, measure, log) ? "installed" : "unavailable");
	if (join) {
		g_join = native::InstallJoin(join);
		log("StripJoin: mode %u, %s", join, g_join ? "installed" : "unavailable");
	}
	if (havok) {
		g_havok = native::InstallHavok(havok, log);
		log("HavokStripCache: mode %u, %s", havok, g_havok ? "installed" : "unavailable");
	}
}

void LogNativeCaches() {
	if (g_havok) native::LogHavok(g_log);
	if (g_join) native::LogJoin(g_log);
}
}  // namespace obng::plugin
