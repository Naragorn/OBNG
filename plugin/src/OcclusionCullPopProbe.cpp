// The pop-in probe: what OcclusionCullPopProbeLogic.h decides, read from the
// game. See OcclusionCullPopProbe.h.

#include "OcclusionCullPopProbe.h"

#include <windows.h>

#include <cmath>
#include <cstring>

#include "OcclusionCullGuard.h"
#include "OcclusionCullPopProbeLogic.h"

namespace obng::plugin {

namespace {

namespace cull = occlusion_cull;
namespace oc = occlusion;
namespace pop = occlusion_cull::pop_probe;

constexpr UInt32 kObjectParentOffset = 0x1C;   // NiAVObject's parent (the probe's)
constexpr UInt32 kGeometryBoundOffset = 0x20;  // its world bound (OcclusionCull.cpp's)
constexpr UInt32 kWindowLines = 64;            // windows written a session

LogFn g_log = nullptr;
bool g_on = false;
UInt32 g_linesLeft = 0;
UInt32 g_windowsLeft = kWindowLines;
pop::Probe g_probe;  // about 0.3 MB, static

bool ReadBound(UInt32 geometry, oc::Bound* out) {
	__try {
		std::memcpy(out, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(geometry + kGeometryBoundOffset)), sizeof(*out));
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

// The far LOD's pieces asked about in the pass before the window's first.
void TakeLods(UInt32 frame, const cull::Table& table) {
	for (const cull::Verdict& v : table.slots) {
		if (v.geometry == 0 || !v.lod || v.seenFrame + 1 != frame) {
			continue;
		}
		oc::Bound bound;
		if (ReadBound(v.geometry, &bound) && !g_probe.AddLod(v.geometry, bound.centre, bound.radius, v.seenFrame)) {
			return;
		}
	}
}

void NameBlip(const pop::Blip& b) {
	if (g_linesLeft == 0 || g_log == nullptr) {
		return;
	}
	--g_linesLeft;
	char name[oc::kNameWidth];
	char parent[oc::kNameWidth];
	OcclusionCullReadName(b.geometry, name);
	UInt32 parentObject = 0;
	__try {
		parentObject = *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(b.geometry + kObjectParentOffset));
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		parentObject = 0;
	}
	OcclusionCullReadName(parentObject, parent);
	g_log("Route: pop probe blip - 0x%08X '%s' in '%s', made at pass %u, %.0f units away: left out at pass %u for %u pass(es) (%s), "
	      "drawn again at pass %u%s",
	      b.geometry, name, parent, b.born, static_cast<double>(b.distance), b.outFrom, b.outPasses, pop::ReasonWords(b.reasons), b.back,
	      (b.reasons & pop::kOutHidden) != 0 ? (b.seenWhileOut ? "; a test of a pass it was left out of saw it" : "; no test saw it while out")
	                                         : "");
}

}  // namespace

void OcclusionCullPopProbePass(UInt32 frame, const cull::Table& table) {
	if (!g_on) {
		return;
	}
	const bool wasOpen = g_probe.Open();
	pop::Summary summary;
	const bool closed = g_probe.Pass(OcclusionCullPlayerCell(), frame, &summary);
	if (closed && g_windowsLeft != 0 && g_log != nullptr) {
		--g_windowsLeft;
		char line[900];
		pop::FormatSummary(summary, line, sizeof(line));
		g_log("%s", line);
	}
	if (g_probe.Open() && (!wasOpen || closed)) {
		TakeLods(frame, table);
	}
}

void OcclusionCullPopProbeAsked(UInt32 geometry, const cull::Decided& decided, cull::Decision final, bool tooSmall, const oc::Bound& bound,
                                const cull::Camera& camera) {
	if (!g_on || !g_probe.Open() || decided.verdict == nullptr) {
		return;
	}
	const std::uint8_t out = final == cull::Decision::kDraw          ? 0
	                         : final == cull::Decision::kSkipFrustum ? pop::kOutFrustum
	                         : tooSmall                              ? pop::kOutSmall
	                                                                 : pop::kOutHidden;
	float d2 = 0.0f;
	for (int k = 0; k < 3; ++k) {
		const float d = bound.centre[k] - camera.position[k];
		d2 += d * d;
	}
	const pop::Blip* blip = g_probe.Asked(geometry, decided.verdict->identity, decided.verdict->seenFrame, decided.made, decided.verdict->lod, out,
	                                      bound.centre, std::sqrt(d2));
	if (blip != nullptr) {
		NameBlip(*blip);
	}
}

void OcclusionCullPopProbeTested(const cull::Test& test, std::uint32_t pixels) {
	if (g_on && !test.control) {
		g_probe.Tested(test.geometry, test.identity, test.skipped, pixels);
	}
}

void OcclusionCullPopProbeInit(LogFn log, UInt32 lines) {
	g_log = log;
	g_on = lines != 0;
	g_linesLeft = lines;
	if (g_on) {
		log("Route: pop probe on - the %u passes after each cell change watched: objects made there that are drawn, left out and drawn "
		    "again, and the far LOD's pieces until something is made in them; up to %u blips named ([Route] OcclusionCullPopProbe)",
		    pop::kWindowPasses, lines);
	}
}

}  // namespace obng::plugin
