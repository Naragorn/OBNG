#include "OcclusionCullSeeThrough.h"

#include <cstdio>
#include <cstring>

#include "OcclusionCullGuard.h"
#include "OcclusionCullQuick.h"

namespace obng::plugin {

namespace {

namespace cull = occlusion_cull;
namespace oc = occlusion;
namespace st = occlusion_cull::see_through;

// NiGeometry's bound (+0x20) and property state (+0xAC); the state's property pointers by type after its reference
// count (+0x08, the alpha property is type 0); a property's flags (+0x18). The same readings as OcclusionCull.cpp's
// and DrawInstancing.cpp's (knowledge/shadow-light-list-remove.md, the property types).
constexpr UInt32 kGeometryBoundOffset = 0x20;
constexpr UInt32 kGeometryPropertyStateOffset = 0xAC;
constexpr UInt32 kPropertyStateSlotsOffset = 0x08;
constexpr UInt32 kPropertyFlagsOffset = 0x18;
constexpr UInt32 kZBufferSlot = 9;              // NiZBufferProperty; its flags: bit 0 tests, bit 1 writes
constexpr UInt32 kObjectParentOffset = 0x1C;    // NiAVObject's parent, as OcclusionCull.cpp reads it

st::Mode g_mode = st::Mode::kBeforeFirstBlended;
bool g_alternate = false;  // [Route] OcclusionCullBeforeBlendAlternate
st::Surfaces g_surfaces;
st::Counts g_counts;
UInt32 g_keptGeometry[st::kSurfacesAtMost] = {};  // the kept surfaces' geometries, for the trace
UInt32 g_endedAt = 0;                             // the record that ended this pass's tests, for the trace

template <class T>
T ReadAt(std::uintptr_t address) {
	return *reinterpret_cast<volatile const T*>(address);
}

bool Blends(UInt32 geometry) {
	const UInt32 state = ReadAt<UInt32>(geometry + kGeometryPropertyStateOffset);
	const UInt32 alpha = state != 0 ? ReadAt<UInt32>(state + kPropertyStateSlotsOffset) : 0;
	return st::Blends(alpha != 0, alpha != 0 ? ReadAt<UInt16>(alpha + kPropertyFlagsOffset) : 0u);
}

// A property's flags as four digits, or "none" for a geometry without it.
void FlagsText(UInt32 geometry, UInt32 slot, char out[8]) {
	const UInt32 state = ReadAt<UInt32>(geometry + kGeometryPropertyStateOffset);
	const UInt32 property = state != 0 ? ReadAt<UInt32>(state + kPropertyStateSlotsOffset + 4 * slot) : 0;
	if (property == 0) {
		std::strcpy(out, "none");
	} else {
		std::snprintf(out, 8, "%04X", ReadAt<UInt16>(property + kPropertyFlagsOffset));
	}
}

// One surface of a traced pass: what it is, where, and how many of the pass's tests it alone would drop.
void LogSurface(LogFn log, const cull::Batch& batch, const char* what, UInt32 geometry, const cull::EyeRects* rects) {
	char name[oc::kNameWidth];
	char parent[oc::kNameWidth];
	char alpha[8];
	char zBuffer[8];
	OcclusionCullReadName(geometry, name);
	OcclusionCullReadName(ReadAt<UInt32>(geometry + kObjectParentOffset), parent);
	FlagsText(geometry, 0, alpha);
	FlagsText(geometry, kZBufferSlot, zBuffer);
	const float* const bound = reinterpret_cast<const float*>(static_cast<std::uintptr_t>(geometry + kGeometryBoundOffset));
	if (rects == nullptr) {
		log("Route: occlusion cull trace pass %u %s: %08X \"%s\" in \"%s\", alpha %s, z-buffer %s, bound %.0f %.0f %.0f r %.0f", batch.frame, what, geometry,
		    name, parent, alpha, zBuffer, static_cast<double>(bound[0]), static_cast<double>(bound[1]), static_cast<double>(bound[2]), static_cast<double>(bound[3]));
		return;
	}
	UInt32 drops = 0;
	for (UInt32 i = 0; i < batch.count; ++i) {
		drops += !batch.tests[i].control && st::ReadsThroughOne(batch.tests[i].rects, *rects) ? 1 : 0;
	}
	const oc::ScreenRect& r = rects->rect[0];
	log("Route: occlusion cull trace pass %u %s: %08X \"%s\" in \"%s\", alpha %s, z-buffer %s, bound %.0f %.0f %.0f r %.0f, rectangle %.0f %.0f - %.0f %.0f at %.5f, "
	    "drops %u of %u tests",
	    batch.frame, what, geometry, name, parent, alpha, zBuffer, static_cast<double>(bound[0]), static_cast<double>(bound[1]), static_cast<double>(bound[2]),
	    static_cast<double>(bound[3]), static_cast<double>(r.left), static_cast<double>(r.top), static_cast<double>(r.right), static_cast<double>(r.bottom),
	    static_cast<double>(r.depth), drops, batch.count);
}

}  // namespace

void OcclusionCullSeeThroughInstall(int iniValue, bool alternate) {
	g_mode = st::ModeFromIni(iniValue);
	g_alternate = alternate;
}

st::Mode OcclusionCullSeeThroughMode() { return g_mode; }

void OcclusionCullSeeThroughBegin() {
	g_surfaces.Reset();
	g_endedAt = 0;
}

bool OcclusionCullSeeThroughEnds(UInt32 geometry, st::Path path, UInt32 renderer, const oc::Viewport ports[2], const float secondEyeOffset[3],
                                 float margin, UInt32 eyes) {
	if (!st::Looked(g_mode, path) || !Blends(geometry)) {
		return false;
	}
	g_counts.shapes += path == st::Path::kShape ? 1 : 0;
	cull::EyeRects rects;
	oc::RectKind kinds[2] = {oc::RectKind::kNoBound, oc::RectKind::kNoBound};
	if (g_mode == st::Mode::kSeeThrough) {
		oc::Bound bound;
		std::memcpy(&bound, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(geometry + kGeometryBoundOffset)), sizeof(bound));
		OcclusionCullRects(renderer, bound, ports, secondEyeOffset, margin, eyes, &rects, kinds);
	}
	const bool full = g_surfaces.count >= st::kSurfacesAtMost;
	const std::uint32_t slot = g_surfaces.count;
	const st::Outcome outcome = st::OnRecord(g_mode, true, rects, kinds, eyes, &g_surfaces);
	if (outcome == st::Outcome::kKept) {
		g_keptGeometry[slot] = geometry;
	} else if (outcome == st::Outcome::kEnds) {
		g_endedAt = geometry;
	}
	if (g_mode == st::Mode::kSeeThrough) {
		g_counts.kept += outcome == st::Outcome::kKept ? 1 : 0;
		g_counts.offScreen += outcome == st::Outcome::kOffScreen ? 1 : 0;
		g_counts.endedFull += outcome == st::Outcome::kEnds && full ? 1 : 0;
		g_counts.endedNoRect += outcome == st::Outcome::kEnds && !full ? 1 : 0;
	}
	return outcome == st::Outcome::kEnds;
}

namespace {

void TracePass(LogFn log, const cull::Batch& batch) {
	for (std::uint32_t i = 0; i < g_surfaces.count; ++i) {
		LogSurface(log, batch, "sees through", g_keptGeometry[i], &g_surfaces.rects[i]);
	}
	if (g_endedAt != 0) {
		LogSurface(log, batch, "tests ended before", g_endedAt, nullptr);
	}
}

}  // namespace

void OcclusionCullSeeThroughKeepTests(cull::Batch* batch, LogFn log) {
	if (g_mode != st::Mode::kSeeThrough || batch == nullptr) {
		return;
	}
	if (batch->traced) {
		TracePass(log, *batch);
	}
	const std::uint32_t before = batch->count;
	batch->count = st::KeepTests(batch->tests, batch->count, g_surfaces, [batch](std::uint32_t from, std::uint32_t to) {
		if (!batch->traced || to >= cull::kTraceTests) {
			return;
		}
		if (from < cull::kTraceTests) {
			std::memcpy(batch->names[to], batch->names[from], sizeof(batch->names[to]));
			std::memcpy(batch->parents[to], batch->parents[from], sizeof(batch->parents[to]));
			batch->bounds[to] = batch->bounds[from];
		} else {
			batch->names[to][0] = '\0';  // a test beyond the named ones moved among them: it has no name
			batch->parents[to][0] = '\0';
			batch->bounds[to] = oc::Bound{};
		}
	});
	g_counts.tests += before;
	g_counts.testsDropped += before - batch->count;
}

void OcclusionCullSeeThroughSummary(LogFn log, std::uint64_t passes) {
	if (log == nullptr || g_mode == st::Mode::kAtFinishEnd) {
		return;
	}
	char line[480];
	st::FormatSummary(g_counts, g_mode, passes, line, sizeof(line));
	log("%s", line);
	g_counts = st::Counts{};
	g_mode = st::NextWindowMode(g_mode, g_alternate);  // the next window's mode; a pass starts with an empty list anyway
}

}  // namespace obng::plugin
