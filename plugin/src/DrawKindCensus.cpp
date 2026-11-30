#include "DrawKindCensus.h"

#include <windows.h>

#include <memory>

#include "DrawKindCensusLogic.h"

namespace obng::plugin {

namespace {

namespace dk = obng::plugin::draw_kind_census;

// Offsets: NiGeometry's property state +0xAC (OcclusionCullSeeThrough.cpp) and its shader +0xBC (RouteStereoDraw.cpp
// kTraceShaderCandidateOffset); NiPropertyState's ten property pointers from +0x08, the texturing property slot 6
// (InstanceGroupLogic.h); NiTransform's translation +0x24 (NiMatrix3 first, 36 bytes; tes4decomp NiTransform.h).
constexpr UInt32 kPropertyState = 0xAC;
constexpr UInt32 kShader = 0xBC;
constexpr UInt32 kTexturingSlot = 0x08 + 4 * 6;
constexpr UInt32 kTranslation = 0x24;

std::unique_ptr<dk::Census> g_census;
LogFn g_log = nullptr;
volatile bool g_active = false;

UInt32 At(UInt32 address) { return address != 0 ? *reinterpret_cast<const volatile UInt32*>(static_cast<std::uintptr_t>(address)) : 0; }

// Under SEH: a layout read wrongly must not end the game - the census is a measurement.
bool Read(UInt32 geometry, UInt32 world, dk::Draw* d) {
	__try {
		const UInt32 shader = At(geometry + kShader);
		d->shaderClass = At(shader);
		d->texturing = At(At(geometry + kPropertyState) + kTexturingSlot);
		if (world != 0) {
			const float* t = reinterpret_cast<const float*>(static_cast<std::uintptr_t>(world + kTranslation));
			d->x = t[0], d->y = t[1], d->z = t[2];
		}
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

}  // namespace

void InstallDrawKindCensus(const char* iniPath, LogFn log) {
	if (iniPath == nullptr || GetPrivateProfileIntA("Probe", "DrawKindCensus", 0, iniPath) == 0 || g_census) {
		return;
	}
	g_census = std::make_unique<dk::Census>();
	g_log = log;
	log("Probe: draw kinds on - one eye pass in %u counted by kind (skinned, moved, still; the still ones' meshes and shader-texture pairs)",
	    static_cast<unsigned>(dk::kEvery));
}

void DrawKindCensusPassBegin(UInt32 frame) {
	if (!g_census || !g_census->Due(frame)) {
		return;
	}
	g_census->Begin();
	g_active = true;
}

void DrawKindCensusPassEnd() {
	if (!g_active) {
		return;
	}
	g_active = false;
	g_census->End();
}

void DrawKindCensusNote(UInt32 geometry, UInt32 data, UInt32 world, bool skinned) {
	if (!g_active || geometry == 0) {
		return;
	}
	dk::Draw d;
	d.geometry = geometry;
	d.data = data;
	d.skinned = skinned;
	if (Read(geometry, skinned ? 0 : world, &d)) {
		g_census->Note(d);
	}
}

void LogDrawKindCensusSummary() {
	if (!g_census || g_log == nullptr) {
		return;
	}
	char line[700];
	g_census->Format(line, sizeof(line));  // read on the summary's thread while the render thread may count: a frame apart at worst
	g_census->NextWindow();
	g_log("%s", line);
}

}  // namespace obng::plugin
