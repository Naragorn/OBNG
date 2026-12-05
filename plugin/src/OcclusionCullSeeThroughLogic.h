#pragma once

// [Route] OcclusionCullBeforeBlend=2, the see-through rectangles. A blended record drawn before the pass's tests is
// see-through, and the depth it writes must not count as cover (the prison bars defect of 2026-11-13,
// docs/subsystems/occlusion-cull.md). Mode 1 sends the tests before the first blended record; in a town that record
// is often a small one near the start of the pass - an NPC's lower teeth, a notice, an easel - and the tests stop
// after a few dozen records (measured 2026-11-26 in the Market District: 35 - 60 tests a pass against about 300, 0 - 1 %
// of the draws left out against 20 %). Mode 2 keeps each blended record's screen rectangles instead, lets the tests
// run to the finish's end, and there drops every test that would read the depth through a kept surface: one whose
// rectangle shares pixels with the surface's in an eye where the surface is not behind the tested bound's nearest
// point. A dropped test gives no verdict, so its geometry is drawn, as a record after mode 1's early end was. A
// blended record without a rectangle that encloses it (it crosses the near plane, has no bound, the viewport is odd)
// or one beyond the list's size ends the tests as in mode 1. Pure logic, the caller is OcclusionCullSeeThrough.cpp.

#include <cstdint>
#include <cstdio>

#include "OcclusionCullLogic.h"
#include "OcclusionProbeLogic.h"

namespace obng::plugin::occlusion_cull::see_through {

namespace oc = occlusion;

constexpr std::uint32_t kSurfacesAtMost = 256;  // a pass's kept surfaces; one more ends the tests as in mode 1

enum class Mode : std::uint8_t {
	kAtFinishEnd,         // 0: the tests at the finish's end, blended records ignored (before 2026-11-13)
	kBeforeFirstBlended,  // 1: the tests before the first blended record (2026-11-13)
	kSeeThrough,          // 2: the tests at the finish's end less those that read through a blended surface
};

constexpr Mode ModeFromIni(int value) {
	return value == 0 ? Mode::kAtFinishEnd : value == 2 ? Mode::kSeeThrough : Mode::kBeforeFirstBlended;
}

constexpr const char* ModeName(Mode mode) {
	return mode == Mode::kAtFinishEnd ? "at the finish's end"
	       : mode == Mode::kSeeThrough ? "see-through rectangles"
	                                   : "before the first blended record";
}

// [Route] OcclusionCullBeforeBlendAlternate: the mode of the next summary window - modes 1 and 2 take turns, so that
// one run compares them under the same crowd (the Market District's crowd changes a run's draws by half, measured
// 2026-11-26); without it, or from mode 0, the mode stays.
constexpr Mode NextWindowMode(Mode current, bool alternate) {
	return !alternate || current == Mode::kAtFinishEnd ? current
	       : current == Mode::kSeeThrough             ? Mode::kBeforeFirstBlended
	                                                  : Mode::kSeeThrough;
}

// How a draw reaches the culler: as a pass record (DrawRenderPass 0x007A9820), as a shape the renderer draws without
// a record of its own (Do_RenderShape 0x007693E0: the sorted blended geometry without a shader), or through a direct
// draw entry. Mode 1 looks at records and shapes; direct draws only in mode 2, as on 2026-11-26.
enum class Path : std::uint8_t { kRecord, kShape, kDirect };

constexpr bool Looked(Mode mode, Path path) { return mode != Mode::kAtFinishEnd && (path != Path::kDirect || mode == Mode::kSeeThrough); }

// Do_RenderShape also runs under a record's draw; that geometry was looked at as its record (its verdict was asked
// about in this frame). A shape nobody asked about in this frame has no record: it is looked at here. Found
// 2026-11-30: the prison gate's OverlayPlane01 - material alpha 0, alpha flags 10ED, depth written - is such a shape,
// and until then no mode saw it.
constexpr bool ShapeHasNoRecord(bool hasVerdict, std::uint32_t seenFrame, std::uint32_t frame) { return !hasVerdict || seenFrame != frame; }

// A record blends when its NiAlphaProperty has the blend bit (flags bit 0), as EndsTestsBefore reads it.
constexpr bool Blends(bool hasAlpha, std::uint32_t alphaFlags) { return hasAlpha && (alphaFlags & 1u) != 0; }

// [Route] OcclusionCullWindSeeThrough: the trees' leaves and fronds as see-through surfaces too (mode 2 only). They
// are alpha-tested and the wind moves them, so the depth they write is not the same two passes running: the depth
// trace of 2026-12-05 found far wall pieces of the Imperial City covered whole by leaf draws when one pass's tests
// went out and free in the next, and a hidden verdict acted on while the leaves moved on is a far object blinking out
// (docs/subsystems/occlusion-cull.md, the pop-in sections). The passes by the record's pass id, the PC's
// eBSSMPassEnum (tes4decomp-public src/BSShader/BSShaderProperty.h): BSSM_LEAVES 14, BSSM_FRONDS 15. The tall
// grass's (BSSM_GRASS_NOALPHABLEND 12, BSSM_GRASSPT_NOALPHABLEND 13) is not counted: the grass off did not stop the
// blink (2026-12-04), and a grass patch's bound covers half the view - its rectangle would drop most tests.
constexpr std::uint32_t kNoPassId = 0xFFFFFFFFu;  // a draw without a record (a shape, a direct draw)
constexpr std::uint32_t kPassLeaves = 14;
constexpr std::uint32_t kPassFronds = 15;

constexpr bool WindMoved(std::uint32_t passId) { return passId == kPassLeaves || passId == kPassFronds; }

// Whether a draw's depth must not count as cover: it blends, or - the rule on, in mode 2 - the wind moves it. Mode 1
// is left out: there a see-through draw sends the tests before it, and the leaves come before the land.
constexpr bool SeeThroughDraw(Mode mode, bool blends, bool wind, std::uint32_t passId) {
	return blends || (wind && mode == Mode::kSeeThrough && WindMoved(passId));
}

// The culler's install line's words for the rule.
constexpr const char* WindNote(Mode mode, bool wind) {
	return !wind                       ? ""
	       : mode == Mode::kSeeThrough ? ", the trees' leaves and fronds see-through (the wind moves them)"
	                                   : ", the trees' leaves and fronds as see-through asked for, but only mode 2 has it: not done";
}

struct Surfaces {
	EyeRects rects[kSurfacesAtMost];
	std::uint32_t count = 0;
	void Reset() { count = 0; }
};

enum class Outcome : std::uint8_t {
	kNotBlended,  // the tests stay open (an opaque record, or mode 0)
	kKept,        // a blended record kept as its rectangles, the tests stay open
	kOffScreen,   // a blended record outside both eyes' frustums: no depth on screen, the tests stay open
	kEnds,        // the tests go out before this record
};

// A record about to be drawn while the pass's tests are still open: what it does to them. `rects` and `kinds` are
// the record's own (RectsFor, with the culler's margin), `eyes` the pass's cameras (2 with the eye data, 1 flat).
inline Outcome OnRecord(Mode mode, bool blends, const EyeRects& rects, const oc::RectKind kinds[2], std::uint32_t eyes, Surfaces* s) {
	if (!blends || mode == Mode::kAtFinishEnd) {
		return Outcome::kNotBlended;
	}
	if (mode == Mode::kBeforeFirstBlended || s->count >= kSurfacesAtMost) {
		return Outcome::kEnds;
	}
	EyeRects keep;
	bool any = false;
	for (std::uint32_t eye = 0; eye < eyes && eye < 2; ++eye) {
		if (kinds[eye] == oc::RectKind::kOutsideFrustum) {
			continue;
		}
		if (kinds[eye] != oc::RectKind::kTestable || !rects.has[eye]) {
			return Outcome::kEnds;  // no rectangle encloses what it draws in this eye
		}
		keep.rect[eye] = rects.rect[eye];
		keep.has[eye] = true;
		any = true;
	}
	if (!any) {
		return Outcome::kOffScreen;
	}
	s->rects[s->count++] = keep;
	return Outcome::kKept;
}

// The two rectangles share pixels (the right and bottom edges are exclusive, as the tests' quads cover them).
constexpr bool Overlap(const oc::ScreenRect& a, const oc::ScreenRect& b) {
	return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}

// Whether a test would read the depth through a kept surface: in an eye where both have a rectangle, the rectangles
// share pixels and the surface's nearest point is not behind the tested bound's nearest point (the test's quad sits
// at that depth; a surface wholly behind it cannot hide it).
inline bool ReadsThrough(const EyeRects& test, const Surfaces& s) {
	for (std::uint32_t i = 0; i < s.count; ++i) {
		for (int eye = 0; eye < 2; ++eye) {
			if (test.has[eye] && s.rects[i].has[eye] && Overlap(test.rect[eye], s.rects[i].rect[eye]) &&
			    s.rects[i].rect[eye].depth <= test.rect[eye].depth) {
				return true;
			}
		}
	}
	return false;
}

// Keeps, in their order, the tests that read through no kept surface and every trace control; a kept test that
// moves down is handed on as move(from, to) so that the trace's names can follow. Returns how many stay.
template <class Move>
std::uint32_t KeepTests(Test* tests, std::uint32_t count, const Surfaces& s, Move&& move) {
	if (s.count == 0) {
		return count;
	}
	std::uint32_t kept = 0;
	for (std::uint32_t i = 0; i < count; ++i) {
		if (!tests[i].control && ReadsThrough(tests[i].rects, s)) {
			continue;
		}
		if (kept != i) {
			tests[kept] = tests[i];
			move(i, kept);
		}
		++kept;
	}
	return kept;
}

struct Counts {
	std::uint64_t kept = 0;         // blended records kept as rectangles
	std::uint64_t offScreen = 0;    // blended records outside both frustums
	std::uint64_t endedNoRect = 0;  // passes whose tests ended at a blended record without a rectangle
	std::uint64_t endedFull = 0;    // passes whose tests ended with the list full
	std::uint64_t tests = 0;        // tests looked at when they went out
	std::uint64_t testsDropped = 0; // of them dropped as reading through
	std::uint64_t shapes = 0;       // blended shapes drawn without a record (Path::kShape)
	std::uint64_t windKept = 0;     // of the kept, the trees' leaf and frond records (SeeThroughDraw's wind rule)
};

inline void FormatSummary(const Counts& c, Mode mode, std::uint64_t passes, char* out, std::size_t capacity) {
	const double p = passes != 0 ? static_cast<double>(passes) : 1.0;
	std::snprintf(out, capacity,
	              "Route: occlusion cull see-through (%s) - %.1f blended records a pass kept as rectangles (%.1f of them the trees' leaves and fronds), "
	              "%.1f off screen; the tests ended early in %llu passes (%llu without a rectangle, %llu with the list full); %.1f of %.1f tests a pass "
	              "dropped as reading through a kept surface; %.1f blended shapes a pass drawn without a record",
	              ModeName(mode), static_cast<double>(c.kept) / p, static_cast<double>(c.windKept) / p, static_cast<double>(c.offScreen) / p,
	              static_cast<unsigned long long>(c.endedNoRect + c.endedFull), static_cast<unsigned long long>(c.endedNoRect),
	              static_cast<unsigned long long>(c.endedFull), static_cast<double>(c.testsDropped) / p, static_cast<double>(c.tests) / p,
	              static_cast<double>(c.shapes) / p);
}

}  // namespace obng::plugin::occlusion_cull::see_through
