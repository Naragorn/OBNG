#include "DrawKindCensus.h"

#include <windows.h>

#include <memory>

#include "DirectDrawCensus.h"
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
constexpr UInt32 kMapsBase = 0x20;     // NiTexturingProperty m_kMaps (NiTArray at +0x1C, its base pointer +0x04)
constexpr UInt32 kMapTexture = 0x08;   // NiTexturingProperty::Map m_spTexture
// After the load the base map is mostly empty (run -201928: 13 base textures among 1 520 still draws); the lit
// geometry's diffuse texture is the shader property's (slot 4): BSShaderPPLightingProperty pspDiffuseTextures +0xBC
// (tes4decomp BSShaderProperty.h), its vtable 0x00A91384 (StereoDrawTimer.cpp), or the one-pass Lighting30ShaderProperty
// 0x00A9576C derived from it (knowledge/lighting-passes.md; tes4decomp Lighting30ShaderProperty.h).
constexpr UInt32 kShadeSlot = 0x08 + 4 * 4;
constexpr UInt32 kPPLightingVtable = 0x00A91384;
constexpr UInt32 kLighting30PropertyVtable = 0x00A9576C;
constexpr UInt32 kDiffuseTextures = 0xBC;
// The shader property's lights (StereoDrawTimer.cpp's reading): the NiTPointerList at +0x6C, its head +0x70, its count
// +0x78 (16 bits); a node's next +0x00, its element +0x08.
constexpr UInt32 kLightsHead = 0x70;
constexpr UInt32 kLightsCount = 0x78;
constexpr UInt32 kNodeElement = 0x08;
constexpr UInt32 kMaxLights = 16;

std::unique_ptr<dk::Census> g_census;
LogFn g_log = nullptr;
volatile bool g_active = false;

UInt32 At(UInt32 address) { return address != 0 ? *reinterpret_cast<const volatile UInt32*>(static_cast<std::uintptr_t>(address)) : 0; }

// Under SEH: a layout read wrongly must not end the game - the census is a measurement. The texture is read apart:
// a slot that holds something else must not drop the draw from the count (2026-11-30, run -201203: 90 draws a frame
// counted of 1 640).
void ReadTexture(UInt32 geometry, dk::Draw* d) {
	__try {
		const UInt32 texturing = At(At(geometry + kPropertyState) + kTexturingSlot);
		d->hasTexturing = texturing != 0;
		d->texturingClass = At(texturing);
		const UInt32 maps = texturing != 0 ? At(texturing + kMapsBase) : 0;
		const UInt32 base = maps != 0 ? At(maps) : 0;  // the first map, the base: null when the property has none
		d->texture = base != 0 ? At(base + kMapTexture) : 0;
		const UInt32 shade = At(At(geometry + kPropertyState) + kShadeSlot);
		if (d->texture == 0 && shade != 0 && (At(shade) == kPPLightingVtable || At(shade) == kLighting30PropertyVtable)) {
			const UInt32 diffuse = At(shade + kDiffuseTextures);
			d->texture = diffuse != 0 ? At(diffuse) : 0;
		}
		if (shade != 0 && (At(shade) == kPPLightingVtable || At(shade) == kLighting30PropertyVtable)) {
			const UInt32 count = At(shade + kLightsCount) & 0xFFFFu;
			UInt32 sum = 0, mix = 0, node = At(shade + kLightsHead);
			for (UInt32 i = 0; i < count && i < kMaxLights && node != 0; ++i, node = At(node)) {
				const UInt32 light = At(node + kNodeElement);
				sum += light;
				mix ^= light * 2654435761u;
			}
			d->lights = count != 0 ? (sum ^ (mix << 1)) : 0;
		}
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		d->texture = 0;
	}
}

bool Read(UInt32 geometry, UInt32 world, dk::Draw* d) {
	ReadTexture(geometry, d);
	__try {
		const UInt32 shader = At(geometry + kShader);
		d->shaderClass = At(shader);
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
	DirectDrawCensusPassBegin(frame);  // [Probe] DirectDrawCensus counts the same passes
	if (!g_census || !g_census->Due(frame)) {
		return;
	}
	g_census->Begin();
	g_active = true;
}

void DrawKindCensusPassEnd() {
	DirectDrawCensusPassEnd();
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
	char line[1000];
	g_census->Format(line, sizeof(line));  // read on the summary's thread while the render thread may count: a frame apart at worst
	g_census->NextWindow();
	g_log("%s", line);
}

}  // namespace obng::plugin
