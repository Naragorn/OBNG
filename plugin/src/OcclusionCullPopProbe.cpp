// The pop-in probe: what OcclusionCullPopProbeLogic.h decides, read from the
// game. See OcclusionCullPopProbe.h.

#include "OcclusionCullPopProbe.h"

#include <windows.h>

#include <cmath>
#include <cstdio>
#include <cstring>

#include "OcclusionCullDepthTrace.h"
#include "OcclusionCullGuard.h"
#include "OcclusionCullOccluderLogLogic.h"
#include "OcclusionCullPopProbeLogic.h"

namespace obng::plugin {

namespace {

namespace cull = occlusion_cull;
namespace oc = occlusion;
namespace pop = occlusion_cull::pop_probe;
namespace ol = occlusion_cull::occluder_log;

constexpr UInt32 kObjectParentOffset = 0x1C;   // NiAVObject's parent (the probe's)
constexpr UInt32 kGeometryBoundOffset = 0x20;  // its world bound (OcclusionCull.cpp's)
constexpr UInt32 kWindowLines = 64;            // windows written a session

LogFn g_log = nullptr;
bool g_on = false;
UInt32 g_linesLeft = 0;
UInt32 g_windowsLeft = kWindowLines;
UInt32 g_tracePasses = 0;    // [Route] OcclusionCullPopProbeTrace
UInt32 g_traceWindows = 4;   // windows traced a session
bool g_occludersOn = false;  // [Route] OcclusionCullPopProbeOccluders
ol::Log g_occluders;         // about 0.9 MB, static
UInt32 g_occluderLines = 24;
// The depth trace's targets ([Probe] OcclusionCullDepthTraceTargets): the far,
// small objects made in a change's pass, handed over as they are decided.
UInt32 g_chosenCount = 0;
occlusion_cull::depth_trace::Target g_chosenTargets[occlusion_cull::depth_trace::kMaxTargets];  // as handed over, for the passes after
constexpr UInt32 kTracedAgainPasses = 48;  // the passes after the change the targets are traced in again
UInt32 g_chosenFrame = 0;
pop::Probe g_probe;  // about 0.3 MB, static

// The bound each object had in the pass it was made, for the blip's line:
// whether the bound the culler tested then was the one it has when drawn again.
struct MadeBound {
	UInt32 geometry = 0;
	oc::Bound bound{};
};
constexpr UInt32 kMadeSlots = 8192;
MadeBound g_made[kMadeSlots];
UInt32 MadeHome(UInt32 geometry) { return ((geometry >> 3) * 2654435761u) >> (32 - 13); }
void NoteMade(UInt32 geometry, const oc::Bound& bound) {
	for (UInt32 i = 0; i < 16; ++i) {
		MadeBound& m = g_made[(MadeHome(geometry) + i) & (kMadeSlots - 1)];
		if (m.geometry == geometry || m.geometry == 0 || i == 15) {
			m.geometry = geometry;
			m.bound = bound;
			return;
		}
	}
}
const oc::Bound* MadeBoundOf(UInt32 geometry) {
	for (UInt32 i = 0; i < 16; ++i) {
		const MadeBound& m = g_made[(MadeHome(geometry) + i) & (kMadeSlots - 1)];
		if (m.geometry == geometry) {
			return &m.bound;
		}
	}
	return nullptr;
}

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

// The draws that stood in front of a blip seen while left out, in the pass
// whose test hid it (the pass before it was left out, or the one before that).
void NameOccluders(const pop::Blip& b) {
	if (!g_occludersOn || g_occluderLines == 0 || g_log == nullptr || (b.reasons & pop::kOutHidden) == 0 || !b.seenWhileOut) {
		return;
	}
	ol::Found f = g_occluders.Occluders(b.outFrom - 1, b.geometry);
	UInt32 pass = b.outFrom - 1;
	if (!f.targetFound) {
		f = g_occluders.Occluders(b.outFrom - 2, b.geometry);
		pass = b.outFrom - 2;
	}
	--g_occluderLines;
	char text[1400];
	int at = std::snprintf(text, sizeof(text), "Route: pop probe occluders - 0x%08X in pass %u: %s", b.geometry, pass,
	                       !f.passLogged ? "the pass not in the log" : !f.targetFound ? "not drawn in the logged passes" : "");
	if (f.targetFound && at > 0) {
		at += std::snprintf(text + at, sizeof(text) - at, "its rectangle %.0f,%.0f-%.0f,%.0f at depth %.6f; %u draw(s) over it and nearer before the tests:",
		                    static_cast<double>(f.target.left), static_cast<double>(f.target.top), static_cast<double>(f.target.right),
		                    static_cast<double>(f.target.bottom), static_cast<double>(f.target.depth), f.considered);
		for (UInt32 i = 0; i < f.namedCount && at > 0 && static_cast<std::size_t>(at) < sizeof(text); ++i) {
			char name[oc::kNameWidth];
			char parent[oc::kNameWidth];
			OcclusionCullReadName(f.named[i].geometry, name);
			UInt32 parentObject = 0;
			__try {
				parentObject = *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(f.named[i].geometry + kObjectParentOffset));
			} __except (EXCEPTION_EXECUTE_HANDLER) {
				parentObject = 0;
			}
			OcclusionCullReadName(parentObject, parent);
			at += std::snprintf(text + at, sizeof(text) - at, " 0x%08X '%s' in '%s' over %.0f%% at %.6f;", f.named[i].geometry, name, parent,
			                    static_cast<double>(100.0f * f.named[i].overlap), static_cast<double>(f.named[i].depth));
		}
	}
	g_log("%s", text);
}

void NameBlip(const pop::Blip& b, const oc::Bound& now) {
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
	const oc::Bound* made = MadeBoundOf(b.geometry);
	const oc::Bound then = made != nullptr ? *made : oc::Bound{};
	g_log("Route: pop probe blip - 0x%08X '%s' in '%s', made at pass %u, %.0f units away: left out at pass %u for %u pass(es) (%s), "
	      "drawn again at pass %u%s; its bound when made %.1f %.1f %.1f r %.1f, when drawn again %.1f %.1f %.1f r %.1f",
	      b.geometry, name, parent, b.born, static_cast<double>(b.distance), b.outFrom, b.outPasses, pop::ReasonWords(b.reasons), b.back,
	      (b.reasons & pop::kOutHidden) != 0 ? (b.seenWhileOut ? "; a test of a pass it was left out of saw it" : "; no test saw it while out")
	                                         : "",
	      static_cast<double>(then.centre[0]), static_cast<double>(then.centre[1]), static_cast<double>(then.centre[2]),
	      static_cast<double>(then.radius), static_cast<double>(now.centre[0]), static_cast<double>(now.centre[1]),
	      static_cast<double>(now.centre[2]), static_cast<double>(now.radius));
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
	const UInt32 opened = g_probe.WindowFrame();
	const bool targets = OcclusionCullDepthTraceTargetsWanted();
	if (targets && opened == frame) {
		g_chosenCount = 0;  // the change's pass: traced, its far small objects handed over as the culler decides their draws
		g_chosenFrame = frame;
		OcclusionCullDepthTraceTargetPass(frame);
	} else if (targets && opened != 0 && g_chosenFrame == opened && frame > opened && frame - opened <= kTracedAgainPasses && g_chosenCount != 0) {
		if (frame == opened + 1 && g_log != nullptr) {
			g_log("Route: pop probe - pass %u traced for the depth trace, %u far object(s) made in it handed over; traced again in the %u passes "
			      "after it as the trace has room",
			      opened, g_chosenCount, kTracedAgainPasses);
		}
		OcclusionCullDepthTraceTargetPassAgain(frame, g_chosenTargets, g_chosenCount);
	}
	g_occluders.Begin(frame, (g_occludersOn || targets) && opened != 0 && frame - opened < ol::kLoggedPasses);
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
	if (decided.made && !decided.verdict->lod) {
		NoteMade(geometry, bound);
	}
	if (blip != nullptr) {
		NameBlip(*blip, bound);
		NameOccluders(*blip);
	}
}

void OcclusionCullPopProbeTested(const cull::Test& test, std::uint32_t pixels) {
	if (g_on && !test.control) {
		g_probe.Tested(test.geometry, test.identity, test.skipped, pixels);
	}
}

bool OcclusionCullPopProbeLogsDraws() { return g_occluders.Logging(); }

// Whether the object's name or its parent's holds the depth trace's target
// name ([Probe] OcclusionCullDepthTraceTargetName; empty: any).
bool NamedAsAsked(UInt32 geometry) {
	const char* const wanted = OcclusionCullDepthTraceTargetName();
	if (wanted == nullptr || wanted[0] == '\0') {
		return true;
	}
	char name[oc::kNameWidth];
	OcclusionCullReadName(geometry, name);
	if (std::strstr(name, wanted) != nullptr) {
		return true;
	}
	UInt32 parentObject = 0;
	__try {
		parentObject = *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(geometry + kObjectParentOffset));
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		parentObject = 0;
	}
	OcclusionCullReadName(parentObject, name);
	return std::strstr(name, wanted) != nullptr;
}

void OcclusionCullPopProbeDrawn(UInt32 geometry, const cull::EyeRects& rects, bool afterTests, bool made, float portArea) {
	if (!rects.has[0]) {
		return;
	}
	if (made && !afterTests && g_chosenFrame != 0 && g_probe.WindowFrame() == g_chosenFrame) {
		occlusion_cull::depth_trace::Target t;
		t.geometry = geometry;
		t.left = rects.rect[0].left;
		t.top = rects.rect[0].top;
		t.right = rects.rect[0].right;
		t.bottom = rects.rect[0].bottom;
		t.depth = rects.rect[0].depth;
		if (occlusion_cull::depth_trace::TargetEligible(t, portArea) && NamedAsAsked(geometry) && OcclusionCullDepthTraceAddTarget(t) &&
		    g_chosenCount < occlusion_cull::depth_trace::kMaxTargets) {
			g_chosenTargets[g_chosenCount++] = t;
		}
	}
	ol::Draw d;
	d.geometry = geometry;
	d.left = rects.rect[0].left;
	d.top = rects.rect[0].top;
	d.right = rects.rect[0].right;
	d.bottom = rects.rect[0].bottom;
	d.depth = rects.rect[0].depth;
	d.afterTests = afterTests;
	g_occluders.Add(d);
}

bool OcclusionCullPopProbeTraceDue(UInt32 frame) {
	const UInt32 opened = g_probe.WindowFrame();
	if (!g_on || g_tracePasses == 0 || opened == 0 || frame - opened >= g_tracePasses || g_traceWindows == 0) {
		return false;
	}
	if (frame - opened + 1 == g_tracePasses) {
		--g_traceWindows;  // the window's last traced pass
	}
	return true;
}

void OcclusionCullPopProbeInit(LogFn log, UInt32 lines, UInt32 trace, bool occluders) {
	g_log = log;
	g_on = lines != 0;
	g_linesLeft = lines;
	g_tracePasses = trace;
	g_occludersOn = occluders;
	if (g_on) {
		log("Route: pop probe on - the %u passes after each cell change watched: objects made there that are drawn, left out and drawn "
		    "again, and the far LOD's pieces until something is made in them; up to %u blips named ([Route] OcclusionCullPopProbe)",
		    pop::kWindowPasses, lines);
	}
}

}  // namespace obng::plugin
