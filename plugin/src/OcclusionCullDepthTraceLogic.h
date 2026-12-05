#pragma once

// [Probe] OcclusionCullDepthTrace (OcclusionCullDepthTrace.cpp), the part
// without the game: which eye pass is traced, which stack words are return
// sites of the game's code, which draws of a traced pass are worth a line and
// what the line says.
//
// The trace answers one question: which device call of an eye pass writes the
// depth the culler's tests read. After every draw the device runs inside the
// traced pass, control rectangles over the left eye's port count the pixels
// whose depth is still at or beyond a fixed depth; a draw after which a count
// fell covered that many pixels with nearer depth. A diagnostic: thousands of
// queries a traced pass.

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace obng::plugin::occlusion_cull::depth_trace {

struct Settings {
	std::uint32_t passes = 0;   // eye passes to trace; 0 off
	std::uint32_t every = 300;  // one pass in this many
	std::uint32_t from = 0;     // none before this eye pass
	std::uint32_t targets = 0;  // [Probe] OcclusionCullDepthTraceTargets: the pop probe's target passes (below); 0 off
};

// ---- The target pass ([Probe] OcclusionCullDepthTraceTargets) -----------------------
//
// The pop-in probe (OcclusionCullPopProbeLogic.h) found distant objects made
// at a cell change tested hidden in their first passes and seen later, and
// the bounds of the draws in front of them could not say what covered them
// (docs/subsystems/occlusion-cull.md). A target pass names the cover by its
// pixels. The cover is there in the change's own pass only (the blips' first
// run of it, 2026-12-05: traced in the pass after, the objects' rectangles
// were free when its tests went out), so that pass is traced: the probe hands
// over up to kMaxTargets objects made in it as the culler decides their draws
// - each with its left eye's rectangle and its bound's nearest depth, as the
// culler tests it, and only far, small ones (TargetEligible) - and from then
// on, after every device call of the finish, a quad over each target's
// rectangle at its depth counts the samples no draw has yet covered nearer
// than that. A call after which a target's count fell covered that many of
// its samples; the calls before the pass's tests went out are the ones that
// could hide it from its test. What covered it before it was handed over
// shows as its count when handed over.

constexpr std::uint32_t kMaxTargets = 16;
constexpr float kTargetDepthFrom = 0.9993f;  // the bound's nearest at about 5,700 units (near 4, far 284,364)
constexpr float kTargetAreaShare = 0.05f;    // of the eye's port: a grass patch's bound covers half the view
constexpr std::uint32_t kCoversNamed = 6;

struct Target {
	std::uint32_t geometry = 0;
	float left = 0.0f;
	float top = 0.0f;
	float right = 0.0f;
	float bottom = 0.0f;
	float depth = 0.0f;  // the bound's nearest
};

struct Cover {
	std::uint32_t call = 0;
	std::uint32_t samples = 0;  // the count's fall at this call
};

struct TargetCovers {
	bool readFirst = false;
	std::uint32_t first = 0;          // samples free after the finish's first call
	bool readAtTests = false;
	std::uint32_t atTests = 0;        // ... after the last call before the tests went out
	std::uint32_t coveredBefore = 0;  // the falls summed over the calls before the tests
	std::uint32_t covers = 0;         // calls with a fall before the tests
	Cover named[kCoversNamed];        // the largest falls, largest first
	std::uint32_t namedCount = 0;
};

// One target's counts, `counts[i]` after call i (read[i] false: not read),
// `calls` of them, the tests out after call `testsAfter` (calls past it are
// not counted; `testsAfter` >= calls: all are).
inline TargetCovers CoversOf(const std::uint32_t* counts, const bool* read, std::uint32_t calls, std::uint32_t testsAfter) {
	TargetCovers t;
	if (calls == 0) {
		return t;
	}
	t.readFirst = read[0];
	t.first = counts[0];
	const std::uint32_t last = testsAfter < calls ? testsAfter : calls - 1;
	t.readAtTests = read[last];
	t.atTests = counts[last];
	std::uint32_t previous = counts[0];
	bool previousRead = read[0];
	for (std::uint32_t i = 1; i <= last; ++i) {
		if (!read[i]) {
			previousRead = false;
			continue;
		}
		if (previousRead && counts[i] < previous) {
			const Cover c{i, previous - counts[i]};
			t.coveredBefore += c.samples;
			++t.covers;
			std::uint32_t at = t.namedCount;
			while (at > 0 && t.named[at - 1].samples < c.samples) {
				--at;
			}
			if (at < kCoversNamed) {
				const std::uint32_t end = t.namedCount < kCoversNamed ? t.namedCount : kCoversNamed - 1;
				for (std::uint32_t k = end; k > at; --k) {
					t.named[k] = t.named[k - 1];
				}
				t.named[at] = c;
				t.namedCount += t.namedCount < kCoversNamed ? 1 : 0;
			}
		}
		previous = counts[i];
		previousRead = true;
	}
	return t;
}

// Whether an object is a target: far (its bound's nearest depth from
// kTargetDepthFrom on) and small on the screen (at most kTargetAreaShare of
// the port's area) - the castle walls, trees and stables that blinked, not
// the grass patches and land blocks whose bounds cover the view.
inline bool TargetEligible(const Target& t, float portArea) {
	const float area = (t.right - t.left) * (t.bottom - t.top);
	return t.geometry != 0 && area > 0.0f && portArea > 0.0f && area <= kTargetAreaShare * portArea && t.depth >= kTargetDepthFrom && t.depth < 1.0f;
}


inline bool Due(std::uint32_t frame, const Settings& s, std::uint32_t tracedSoFar) {
	return s.passes != 0 && tracedSoFar < s.passes && s.every != 0 && frame >= s.from && frame % s.every == 0;
}

// Oblivion.exe's .text (read from the image's section table: 0x00401000, 0x626C39 bytes).
constexpr std::uint32_t kCodeBegin = 0x00401000u;
constexpr std::uint32_t kCodeEnd = 0x00A27C39u;

inline bool InCode(std::uint32_t address) {
	return address >= kCodeBegin + 7 && address < kCodeEnd;
}

// Whether the seven bytes before an address end in a call instruction, so
// that the address can be a return site: call rel32, call [abs32], and the
// FF /2 forms through a register with no, an 8-bit or a 32-bit displacement
// (without SIB, and [esp+disp8]).
inline bool AfterCall(const std::uint8_t before[7]) {
	const auto slashTwo = [](std::uint8_t modrm) { return ((modrm >> 3) & 7) == 2; };
	const auto mod = [](std::uint8_t modrm) { return modrm >> 6; };
	const auto rm = [](std::uint8_t modrm) { return modrm & 7; };
	if (before[2] == 0xE8) {
		return true;  // call rel32
	}
	if (before[1] == 0xFF && before[2] == 0x15) {
		return true;  // call [abs32]
	}
	if (before[5] == 0xFF && slashTwo(before[6]) && (mod(before[6]) == 3 || (mod(before[6]) == 0 && rm(before[6]) != 4 && rm(before[6]) != 5))) {
		return true;  // call reg, call [reg]
	}
	if (before[4] == 0xFF && slashTwo(before[5]) && mod(before[5]) == 1 && rm(before[5]) != 4) {
		return true;  // call [reg+disp8]
	}
	if (before[3] == 0xFF && before[4] == 0x54 && before[5] == 0x24) {
		return true;  // call [esp+disp8]
	}
	if (before[1] == 0xFF && slashTwo(before[2]) && mod(before[2]) == 2 && rm(before[2]) != 4) {
		return true;  // call [reg+disp32]
	}
	return false;
}

// The first `max` stack words that are return sites in the game's code.
// bytesBefore(address) gives the seven bytes before it, or nullptr.
template <class BytesBefore>
std::uint32_t Sites(const std::uint32_t* words, std::uint32_t count, BytesBefore&& bytesBefore, std::uint32_t* out, std::uint32_t max) {
	std::uint32_t found = 0;
	for (std::uint32_t i = 0; i < count && found < max; ++i) {
		if (!InCode(words[i])) {
			continue;
		}
		const std::uint8_t* before = bytesBefore(words[i]);
		if (before != nullptr && AfterCall(before)) {
			out[found++] = words[i];
		}
	}
	return found;
}

constexpr std::uint32_t kControls = 2;
constexpr float kDepths[kControls] = {0.99f, 1.0f};  // "far" pixels, and pixels no draw has written
constexpr std::uint32_t kSites = 4;
constexpr std::uint32_t kNameWidth = 40;

enum class Call : std::uint8_t { kDraw, kIndexed, kDrawUp, kIndexedUp, kClear };

inline const char* CallName(Call call) {
	switch (call) {
	case Call::kDraw: return "DrawPrimitive";
	case Call::kIndexed: return "DrawIndexedPrimitive";
	case Call::kDrawUp: return "DrawPrimitiveUP";
	case Call::kIndexedUp: return "DrawIndexedPrimitiveUP";
	case Call::kClear: return "Clear";
	}
	return "?";
}

// One device call of a traced pass. `sinceNoted` counts the device draws since
// the renderer last announced a geometry (0: none announced in this pass); the
// route draws an announced geometry once an eye, so a higher count is a draw
// nobody announced.
struct Draw {
	Call call = Call::kDraw;
	std::uint32_t primitives = 0;  // a clear: its flags
	std::uint32_t caller = 0;      // the device call's return address
	std::uint32_t sites[kSites] = {};
	std::uint32_t siteCount = 0;
	std::uint32_t target = 0;
	std::uint32_t depthSurface = 0;
	std::uint32_t port[4] = {};
	float minZ = 0.0f;
	float maxZ = 1.0f;
	std::uint32_t zEnable = 0, zWrite = 0, zFunc = 0, colourWrite = 0, blend = 0, srcBlend = 0, destBlend = 0, alphaTest = 0, alphaRef = 0,
	              stencil = 0;
	std::uint32_t vertexShader = 0, pixelShader = 0;
	std::uint32_t passId = 0;
	std::uint32_t sinceNoted = 0;
	bool inner = false;  // inside a pass that runs inside the eye pass
	char name[kNameWidth] = {};
	std::uint32_t pixels[kControls] = {};
	bool read[kControls] = {};
};

// A line for this call: it changed a count, it is the pass's first, it is a
// clear, the surfaces changed, a count could not be read, or it writes depth
// and no colour.
inline bool Worth(const Draw* previous, const Draw& d) {
	if (previous == nullptr || d.call == Call::kClear || d.target != previous->target || d.depthSurface != previous->depthSurface) {
		return true;
	}
	for (std::uint32_t i = 0; i < kControls; ++i) {
		if (!d.read[i] || !previous->read[i] || d.pixels[i] != previous->pixels[i]) {
			return true;
		}
	}
	return d.zEnable != 0 && d.zWrite != 0 && (d.colourWrite & 0xF) == 0;
}

inline int Format(std::uint32_t frame, std::uint32_t index, const Draw& d, const Draw* previous, const char* callerModule, char* out,
                  std::size_t size) {
	char counts[96] = "";
	int at = 0;
	for (std::uint32_t i = 0; i < kControls; ++i) {
		char change[32] = "";
		if (d.read[i] && previous != nullptr && previous->read[i] && d.pixels[i] != previous->pixels[i]) {
			std::snprintf(change, sizeof(change), " (%+lld)", static_cast<long long>(d.pixels[i]) - static_cast<long long>(previous->pixels[i]));
		}
		if (d.read[i]) {
			at += std::snprintf(counts + at, sizeof(counts) - static_cast<std::size_t>(at), "%s%.3g: %u%s", i == 0 ? "" : ", ",
			                    static_cast<double>(kDepths[i]), d.pixels[i], change);
		} else {
			at += std::snprintf(counts + at, sizeof(counts) - static_cast<std::size_t>(at), "%s%.3g: not read", i == 0 ? "" : ", ",
			                    static_cast<double>(kDepths[i]));
		}
	}
	char sites[64] = "";
	at = 0;
	for (std::uint32_t i = 0; i < d.siteCount && i < kSites; ++i) {
		at += std::snprintf(sites + at, sizeof(sites) - static_cast<std::size_t>(at), "%s%08X", i == 0 ? "" : " ", d.sites[i]);
	}
	return std::snprintf(out, size,
	                     "Probe: depth trace pass %u call %u %s %u from %s+%X [%s]%s - pixels at or beyond %s | \"%s\" pass id %u, draw %u since "
	                     "announced | target %08X depth %08X port %u,%u %ux%u z %.2f..%.2f | Z %u write %u func %u, colour %X, blend %u (%u/%u), "
	                     "alpha test %u ref %u, stencil %u | vs %08X ps %08X",
	                     frame, index, CallName(d.call), d.primitives, callerModule, d.caller, sites, d.inner ? " (inner pass)" : "", counts, d.name,
	                     d.passId, d.sinceNoted, d.target, d.depthSurface, d.port[0], d.port[1], d.port[2], d.port[3], static_cast<double>(d.minZ),
	                     static_cast<double>(d.maxZ), d.zEnable, d.zWrite, d.zFunc, d.colourWrite, d.blend, d.srcBlend, d.destBlend, d.alphaTest,
	                     d.alphaRef, d.stencil, d.vertexShader, d.pixelShader);
}

}  // namespace obng::plugin::occlusion_cull::depth_trace
