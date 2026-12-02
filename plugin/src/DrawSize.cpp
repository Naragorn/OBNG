#include "DrawSize.h"

#include <windows.h>

#include <cstdlib>

#include "DrawSizeLogic.h"
#include "OcclusionCull.h"
#include "OcclusionCullEngine.h"

namespace obng::plugin {

namespace {

namespace sz = obng::plugin::draw_size;

// The renderer and its projection matrix (re/functions/0x00762640.md: +0x9C0; its first element is the x scale).
constexpr UInt32 kRendererGlobal = 0x00B3F928;
constexpr UInt32 kRendererProjOffset = 0x9C0;

sz::State g_state;
sz::Counts g_last;
LogFn g_log = nullptr;
bool g_on = false;
UInt32 g_frame = 0;
float g_eye[3] = {};
float g_focal = 0.0f;

// The pass's camera and focal length, read at the pass's first draw.
void BeginPass(UInt32 frame, UInt32 eyeWidth) {
	g_frame = frame;
	g_state.Pass();
	float direction[3];
	const UInt32 renderer = *reinterpret_cast<volatile const UInt32*>(static_cast<std::uintptr_t>(kRendererGlobal));
	g_focal = 0.0f;
	if (renderer != 0 && OcclusionCullLastCamera(g_eye, direction)) {
		// The culler's camera is the inverse view's translation, relative to the engine's origin (OcclusionCullEngine.h);
		// the bounds are the world's.
		const float* const origin = reinterpret_cast<const float*>(static_cast<std::uintptr_t>(occlusion_cull::engine::kOriginGlobal));
		for (int k = 0; k < 3; ++k) {
			g_eye[k] += origin[k];
		}
		g_focal = sz::FocalPixels(*reinterpret_cast<const float*>(static_cast<std::uintptr_t>(renderer + kRendererProjOffset)), eyeWidth);
	}
}

}  // namespace

void InstallDrawSize(const char* iniPath, LogFn log) {
	char text[32] = "";
	GetPrivateProfileStringA("Route", "OcclusionCullSmall", "0", text, sizeof(text), iniPath);
	const float limit = static_cast<float>(std::strtod(text, nullptr));
	const bool census = GetPrivateProfileIntA("Probe", "DrawSizeCensus", 0, iniPath) != 0;
	if (!census && !(limit > 0.0f)) {
		return;
	}
	g_log = log;
	g_state.Set(limit > 0.0f ? limit : 0.0f, GetPrivateProfileIntA("Route", "OcclusionCullSmallAlternate", 0, iniPath) != 0);
	g_on = true;
	log("Probe: draw sizes - the eye pass's draws counted by their bound's radius on screen%s (needs [Route] OcclusionCull)",
	    limit > 0.0f ? "; [Route] OcclusionCullSmall leaves out the plain draws under its limit" : "");
}

bool DrawSizeSmall(const occlusion::Bound& bound, UInt32 frame, UInt32 eyeWidth, bool skinned, bool lod, bool drawn) {
	if (!g_on) {
		return false;
	}
	if (frame != g_frame) {
		BeginPass(frame, eyeWidth);
	}
	if (g_focal > 0.0f) {
		const float dx = bound.centre[0] - g_eye[0], dy = bound.centre[1] - g_eye[1], dz = bound.centre[2] - g_eye[2];
		const float reach = sz::kNearUnits + bound.radius;
		if (dx * dx + dy * dy + dz * dz < reach * reach) {
			g_state.NoteNear(skinned, drawn);
		}
	}
	return g_state.Note(sz::ScreenRadius(bound.centre, bound.radius, g_eye, g_focal), skinned, lod, drawn);
}

void LogDrawSizeSummary() {
	if (!g_on || g_log == nullptr) {
		return;
	}
	const sz::Counts now = g_state.Total();  // read while the render thread counts: a window may be a draw apart
	char line[900];
	sz::FormatSummary(sz::Window(now, g_last), g_state.Limit(), line, sizeof(line));
	g_last = now;
	g_state.NextWindow();
	g_log("%s", line);
}

}  // namespace obng::plugin
