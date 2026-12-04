#pragma once

// The pop-in probe ([Route] OcclusionCullPopProbe; OBVR, Nadi 2026-12-04:
// "wenn ich eine zelle wechsel ... poppen in der entfernung dinge auf ... die
// flickern noch etwas also kurz da dann weg statt direkt da"). It watches the
// passes after the player's cell changed and tells two causes of "there, gone,
// there" apart, free of the engine so every flow has a test
// (plugin/tests/OcclusionCullPopProbeLogicTest.cpp):
//
// - A blip: an object made in the window (its verdict's identity new) that is
//   drawn, then left out of one pass or more, then drawn again. Why it was
//   left out is kept per pass: a hidden verdict (the culler, Decide's kSkip),
//   too small (OcclusionCullSmall), outside both frustums, or not asked at all
//   (no draw reached the culler: a node it left out, the engine's own cull, a
//   fade). A blip left out by a hidden verdict whose own pass's test saw
//   pixels was a hole on the screen the culler made.
// - The far LOD's gap: the far LOD's pieces drawn when the cell changed, the
//   pass each stops being drawn (the engine hides a cell's LOD when the cell
//   comes into the loaded grid, 0x00483D60 read), and the first object made
//   inside its bound. Made at or before the LOD went: no gap. Made later: the
//   passes between are a gap the engine leaves - nothing there.
//
// Only inside a window (kWindowPasses after a change); nothing outside it.
// Cost inside: a lookup per new decision, a sweep of the tracked objects and
// the LOD pieces per pass, and for each object made a check against the LOD
// pieces (at most kLods).

#include <cstddef>
#include <cstdint>
#include <initializer_list>

#include "OcclusionCullLogic.h"

namespace obng::plugin::occlusion_cull::pop_probe {

constexpr std::uint32_t kWindowPasses = 64;   // passes watched after a change (about 0.7 s at 90 Hz)
constexpr std::uint32_t kTrackedSlots = 8192;  // objects made in a window, open addressing (power of two)
constexpr std::uint32_t kTrackedMost = 4096;   // at most this many taken, so a probe always finds an empty slot
constexpr std::uint32_t kLods = 512;           // far LOD pieces watched
constexpr std::uint32_t kBlipsKept = 32;       // blips a window keeps for naming
constexpr float kFarUnits = 4096.0f;           // a blip this far is "in the distance" (a cell's side)
static_assert((kTrackedSlots & (kTrackedSlots - 1)) == 0, "the slots are a power of two");

// Why an object was not drawn in a pass, as bits.
enum Out : std::uint8_t {
	kOutHidden = 1,    // a hidden verdict (the culler)
	kOutSmall = 2,     // too small ([Route] OcclusionCullSmall)
	kOutFrustum = 4,   // outside both eyes' frustums
	kOutNotAsked = 8,  // no draw of it reached the culler this pass
};

struct Tracked {
	std::uint32_t geometry = 0;  // 0: empty
	std::uint32_t identity = 0;
	std::uint32_t born = 0;       // the pass it was made in (first asked)
	std::uint32_t asked = 0;      // the last pass it was asked about
	std::uint32_t outFrom = 0;    // the first pass of the current gap; 0 none
	std::uint32_t outPasses = 0;  // the passes of the current gap
	float distance = 0.0f;        // from the camera, at birth
	std::uint8_t reasons = 0;     // Out bits of the current gap
	bool shownOnce = false;       // drawn in some pass already
	bool seenWhileOut = false;    // a test of a pass it was left out of saw pixels
};

struct Blip {
	std::uint32_t geometry = 0;
	std::uint32_t born = 0;
	std::uint32_t outFrom = 0;
	std::uint32_t outPasses = 0;
	std::uint32_t back = 0;  // the pass it was drawn again
	float distance = 0.0f;
	std::uint8_t reasons = 0;
	bool seenWhileOut = false;
};

struct Lod {
	std::uint32_t geometry = 0;
	float centre[3] = {0.0f, 0.0f, 0.0f};
	float radius = 0.0f;
	std::uint32_t asked = 0;      // the last pass it was asked about
	std::uint32_t gone = 0;       // the first pass it was not; 0 not gone
	std::uint32_t firstMade = 0;  // the first pass an object was made inside its bound; 0 none
};

struct Summary {
	std::uint32_t frame = 0;    // the pass the change was seen at
	std::uint32_t changes = 0;  // cell changes inside the window
	std::uint32_t made = 0;     // objects made (tracked)
	std::uint32_t madeHidden = 0;  // not drawn in the pass they were made in
	std::uint32_t notTracked = 0;  // made past kTrackedMost
	std::uint32_t blips = 0;
	std::uint32_t blipsBy[4] = {0, 0, 0, 0};  // by Out bit: hidden, small, frustum, not asked (a blip may have several)
	std::uint32_t blipsHiddenSeen = 0;        // by a hidden verdict, the test of a pass it was left out of seeing pixels
	std::uint32_t blipsFar = 0;
	std::uint32_t longestBlip = 0;  // passes
	std::uint32_t lods = 0;         // far LOD pieces drawn at the change
	std::uint32_t lodsGone = 0;
	std::uint32_t lodsNoGap = 0;     // an object made inside it at or before it went
	std::uint32_t lodsGap = 0;       // the first object made inside it after it went
	std::uint32_t longestGap = 0;    // passes
	std::uint32_t lodsNotRefilled = 0;  // gone, and nothing made inside it in the window
	Blip kept[kBlipsKept];
	std::uint32_t keptCount = 0;
};

inline std::uint32_t BitIndex(std::uint8_t bit) { return bit == kOutHidden ? 0 : bit == kOutSmall ? 1 : bit == kOutFrustum ? 2 : 3; }

inline bool Inside(const Lod& lod, const float centre[3]) {
	float d2 = 0.0f;
	for (int k = 0; k < 3; ++k) {
		const float d = centre[k] - lod.centre[k];
		d2 += d * d;
	}
	return d2 <= lod.radius * lod.radius;
}

class Probe {
public:
	bool Open() const { return open_; }

	// The player's cell at a pass's begin (0: none, a load), and the pass that
	// begins. A change opens a window (one already open runs on); true once
	// when a window closes, with what was seen in it. The pass before is closed
	// first: what of the tracked was not asked in it.
	bool Pass(std::uint32_t cell, std::uint32_t frame, Summary* out) {
		bool closed = false;
		if (open_) {
			EndPass(frame - 1);
			if (frame - summary_.frame >= kWindowPasses) {
				Close(out);
				closed = true;
			}
		}
		if (cell != 0 && cell_ != 0 && cell != cell_) {
			if (!open_) {
				Begin(frame);
			}
			++summary_.changes;
		}
		if (cell != 0) {
			cell_ = cell;
		}
		return closed;
	}

	// A far LOD piece drawn when the window opened (called right after Pass
	// opened it, from the verdict table: the pieces asked about in the last
	// pass). False when the list is full.
	bool AddLod(std::uint32_t geometry, const float centre[3], float radius, std::uint32_t asked) {
		if (!open_ || lodCount_ >= kLods) {
			return false;
		}
		Lod& l = lods_[lodCount_++];
		l = Lod{};
		l.geometry = geometry;
		for (int k = 0; k < 3; ++k) {
			l.centre[k] = centre[k];
		}
		l.radius = radius;
		l.asked = asked;
		++summary_.lods;
		return true;
	}

	// A decision, the first of its pass for the geometry. `made`: its verdict's
	// identity is new (Decided::made). `out`: 0 drawn, else the Out bit.
	// Returns the blip it ended, if it ended one (the caller names it).
	const Blip* Asked(std::uint32_t geometry, std::uint32_t identity, std::uint32_t frame, bool made, bool lod, std::uint8_t out,
	                  const float centre[3], float distance) {
		if (!open_ || geometry == 0) {
			return nullptr;
		}
		if (lod) {
			for (std::uint32_t i = 0; i < lodCount_; ++i) {
				if (lods_[i].geometry == geometry) {
					lods_[i].asked = frame;
				}
			}
			return nullptr;
		}
		Tracked* t = Find(geometry);
		if (made) {
			NoteMade(centre, frame);
			if (t == nullptr) {
				t = Take(geometry);
			}
			if (t == nullptr) {
				++summary_.notTracked;
				return nullptr;
			}
			*t = Tracked{};
			t->geometry = geometry;
			t->identity = identity;
			t->born = frame;
			t->distance = distance;
			++summary_.made;
			if (out != 0) {
				++summary_.madeHidden;
			}
		}
		if (t == nullptr || t->identity != identity) {
			return nullptr;  // made before the window, or another object at the address
		}
		t->asked = frame;
		return Step(*t, frame, out);
	}

	// A test's result came back: `skipped` it was left out of its pass.
	void Tested(std::uint32_t geometry, std::uint32_t identity, bool skipped, std::uint32_t pixels) {
		if (!open_ || !skipped || pixels == 0) {
			return;
		}
		Tracked* t = Find(geometry);
		if (t != nullptr && t->identity == identity && t->outFrom != 0) {
			t->seenWhileOut = true;
		}
	}

	std::uint32_t TrackedCount() const { return trackedCount_; }
	// The pass the open window's change was seen at; 0 with none open.
	std::uint32_t WindowFrame() const { return open_ ? summary_.frame : 0; }

private:
	void Begin(std::uint32_t frame) {
		open_ = true;
		summary_ = Summary{};
		summary_.frame = frame;
		for (Tracked& t : tracked_) {
			t = Tracked{};
		}
		trackedCount_ = 0;
		lodCount_ = 0;
	}

	static std::uint32_t Home(std::uint32_t geometry) { return ((geometry >> 3) * 2654435761u) >> (32 - 13); }

	Tracked* Find(std::uint32_t geometry) {
		for (std::uint32_t i = 0; i < kTrackedSlots; ++i) {
			Tracked& t = tracked_[(Home(geometry) + i) & (kTrackedSlots - 1)];
			if (t.geometry == geometry) {
				return &t;
			}
			if (t.geometry == 0) {
				return nullptr;
			}
		}
		return nullptr;
	}

	Tracked* Take(std::uint32_t geometry) {
		if (trackedCount_ >= kTrackedMost) {
			return nullptr;
		}
		for (std::uint32_t i = 0; i < kTrackedSlots; ++i) {
			Tracked& t = tracked_[(Home(geometry) + i) & (kTrackedSlots - 1)];
			if (t.geometry == 0) {
				++trackedCount_;
				return &t;
			}
		}
		return nullptr;
	}

	// An object made at `frame` with its bound's centre: the LOD pieces it
	// stands in are refilled (the first time only).
	void NoteMade(const float centre[3], std::uint32_t frame) {
		for (std::uint32_t i = 0; i < lodCount_; ++i) {
			Lod& l = lods_[i];
			if (l.firstMade == 0 && Inside(l, centre)) {
				l.firstMade = frame;
			}
		}
	}

	const Blip* Step(Tracked& t, std::uint32_t frame, std::uint8_t out) {
		if (out != 0) {
			if (t.shownOnce) {
				if (t.outFrom == 0) {
					t.outFrom = frame;
				}
				++t.outPasses;
				t.reasons |= out;
			}
			return nullptr;
		}
		const Blip* ended = nullptr;
		if (t.outFrom != 0) {
			ended = Record(t, frame);
		}
		t.shownOnce = true;
		t.outFrom = 0;
		t.outPasses = 0;
		t.reasons = 0;
		t.seenWhileOut = false;
		return ended;
	}

	const Blip* Record(const Tracked& t, std::uint32_t frame) {
		Blip b;
		b.geometry = t.geometry;
		b.born = t.born;
		b.outFrom = t.outFrom;
		b.outPasses = t.outPasses;
		b.back = frame;
		b.distance = t.distance;
		b.reasons = t.reasons;
		b.seenWhileOut = t.seenWhileOut;
		Summary& s = summary_;
		++s.blips;
		for (std::uint8_t bit : {kOutHidden, kOutSmall, kOutFrustum, kOutNotAsked}) {
			if ((b.reasons & bit) != 0) {
				++s.blipsBy[BitIndex(bit)];
			}
		}
		if ((b.reasons & kOutHidden) != 0 && b.seenWhileOut) {
			++s.blipsHiddenSeen;
		}
		if (b.distance >= kFarUnits) {
			++s.blipsFar;
		}
		s.longestBlip = b.outPasses > s.longestBlip ? b.outPasses : s.longestBlip;
		last_ = b;
		if (s.keptCount < kBlipsKept) {
			s.kept[s.keptCount++] = b;
		}
		return &last_;
	}

	// The pass `frame` ended: a tracked object drawn before and not asked in
	// it was left out of it; a LOD piece not asked in it is gone.
	void EndPass(std::uint32_t frame) {
		for (Tracked& t : tracked_) {
			if (t.geometry != 0 && t.shownOnce && t.asked != frame && t.born < frame) {
				if (t.outFrom == 0) {
					t.outFrom = frame;
				}
				++t.outPasses;
				t.reasons |= kOutNotAsked;
				t.asked = frame;  // counted once per pass
			}
		}
		for (std::uint32_t i = 0; i < lodCount_; ++i) {
			Lod& l = lods_[i];
			if (l.gone == 0 && l.asked < frame) {
				l.gone = frame;
			}
		}
	}

	void Close(Summary* out) {
		Summary& s = summary_;
		for (std::uint32_t i = 0; i < lodCount_; ++i) {
			const Lod& l = lods_[i];
			if (l.gone == 0) {
				continue;
			}
			++s.lodsGone;
			if (l.firstMade == 0) {
				++s.lodsNotRefilled;
			} else if (l.firstMade <= l.gone) {
				++s.lodsNoGap;
			} else {
				++s.lodsGap;
				const std::uint32_t gap = l.firstMade - l.gone;
				s.longestGap = gap > s.longestGap ? gap : s.longestGap;
			}
		}
		*out = s;
		open_ = false;
	}

	std::uint32_t cell_ = 0;
	bool open_ = false;
	Summary summary_;
	Tracked tracked_[kTrackedSlots];
	std::uint32_t trackedCount_ = 0;
	Lod lods_[kLods];
	std::uint32_t lodCount_ = 0;
	Blip last_;
};

// The window's line.
inline int FormatSummary(const Summary& s, char* out, std::size_t capacity) {
	oc::LineWriter line{out, capacity};
	line.Text("Route: pop probe after a cell change - pass %u, %u change(s), %u passes: %u object(s) made (%u not drawn in their first pass, "
	          "%u past the probe's room); %u blip(s) - drawn, left out, drawn again - %u by a hidden verdict (%u of them seen by the test of "
	          "a pass they were left out of), %u as too small, %u outside the frustums, %u not asked; %u at %.0f units or farther, the "
	          "longest %u pass(es). The far LOD: %u piece(s) drawn at the change, %u gone in the window - %u refilled at or before they "
	          "went, %u after a gap (the longest %u pass(es)), %u not refilled",
	          s.frame, s.changes, kWindowPasses, s.made, s.madeHidden, s.notTracked, s.blips, s.blipsBy[0], s.blipsHiddenSeen, s.blipsBy[1],
	          s.blipsBy[2], s.blipsBy[3], s.blipsFar, static_cast<double>(kFarUnits), s.longestBlip, s.lods, s.lodsGone, s.lodsNoGap,
	          s.lodsGap, s.longestGap, s.lodsNotRefilled);
	return line.at;
}

// The reasons as words, for a blip's line.
inline const char* ReasonWords(std::uint8_t reasons) {
	switch (reasons) {
		case kOutHidden:
			return "a hidden verdict";
		case kOutSmall:
			return "too small";
		case kOutFrustum:
			return "outside the frustums";
		case kOutNotAsked:
			return "not asked";
		case 0:
			return "none";
		default:
			return "several";
	}
}

}  // namespace obng::plugin::occlusion_cull::pop_probe
