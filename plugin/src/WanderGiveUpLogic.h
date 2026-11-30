#pragma once
// [Route] WanderGiveUp: an actor that cannot get a path to the furniture it chose stops holding the frame's one
// wander decision forever.
//
// Read 2026-11-30 in HighProcess::ProcessWander 0x006384B0 (tes4decomp's name; the bytes with dumpbin): with its
// movement complete, not sitting (+0x11D, the getter 0x0064B090 at vtable +0x36C, is 0), a piece of furniture chosen
// (pCurrentFurniture +0x120) and farther than 60 units from the chosen marker (+0x128, the double 60.0 at 0x00A2FCC8),
// the actor takes the frame's wander decision (the byte 0x00B3B935 HighProcess::bWanderStarted, cleared at 0x00677EC0)
// and asks for a path to the marker: SetupPathFinding, vtable +0x3DC (0x0064CD60), called at 0x006388D0, back at
// 0x006388D2. When that returns false the wander returns (je 0x006397A8) and nothing clears the choice; with a
// package radius of 60 or more the 20 s acquire timer is skipped (decomp, line ~9575). So an actor whose path is
// never built holds the frame's decision in every frame, and every other wandering actor stands.
//
// Why the path is never built in Anvil's harbour (a pending background request, or a failed one asked again each
// frame) is not measured.
//
//   0 off: the vtable slot stays the game's own.
//   1 counted: every false return at that call is counted per actor and piece of furniture; a run of them longer than
//     the limit is logged once and kept.
//   2 give up: as 1, and the first false return past the limit drops the choice (the plugin writes what the game's
//     own reset of a choice leaves behind, WanderGiveUp.cpp); the next frame the actor wanders anew.
//   3 alternating: the summary's windows in turn as 1 and 2.
//
// Class B: the actor drops a furniture choice it could not reach; the game keeps it forever.

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::plugin::wander_give_up {

enum class Rule { kOff, kCounted, kGiveUp, kAlternate };

// GUESSED, not measured: a background path normally answers within frames, so 3 s of nothing but false returns
// means the actor is stuck; it bounds the held decision at 3 s instead of forever.
constexpr std::uint32_t kLimitMs = 3000;
// GUESSED: a stuck actor asks every frame (10 - 35 ms); a gap longer than 1 s (a menu, a load, the actor out of the
// high list, another actor deciding first) means the false returns were not one run.
constexpr std::uint32_t kGapMs = 1000;
constexpr std::size_t kSlots = 32;

constexpr Rule RuleFromIni(int value) {
	return value == 1 ? Rule::kCounted : value == 2 ? Rule::kGiveUp : value == 3 ? Rule::kAlternate : Rule::kOff;
}

constexpr const char* RuleName(Rule rule) {
	return rule == Rule::kCounted ? "counted" : rule == Rule::kGiveUp ? "give up past the limit" : rule == Rule::kAlternate ? "alternating" : "off";
}

enum class Verdict {
	kNone,    // nothing to do or to log
	kPassed,  // the run has just gone past the limit and is kept: log it
	kGiveUp,  // drop the choice now and log it
};

struct Outcome {
	Verdict verdict = Verdict::kNone;
	std::uint32_t ms = 0;     // the run's length so far
	std::uint32_t count = 0;  // its false returns
};

// 32-bit counts: read by the summary while the game's thread counts, they cannot tear on a 32-bit machine.
struct Counts {
	std::uint32_t calls = 0;      // path setups at the furniture branch
	std::uint32_t falses = 0;     // of them false
	std::uint32_t passed = 0;     // runs that went past the limit
	std::uint32_t gaveUp = 0;     // choices dropped
	std::uint32_t longestMs = 0;  // the longest run since the start
};

class State {
public:
	void Set(Rule rule) {
		*this = State{};
		rule_ = rule;
		now_ = rule == Rule::kAlternate ? Rule::kCounted : rule;
	}

	void NextWindow() {
		if (rule_ == Rule::kAlternate) {
			now_ = now_ == Rule::kCounted ? Rule::kGiveUp : Rule::kCounted;
		}
	}

	// The path setup at the furniture branch returned `ok` for `process`, whose chosen furniture is `furniture`, at
	// `nowMs` (a millisecond clock that may wrap). `clearable`: the plugin can drop the choice now.
	Outcome Returned(std::uint32_t process, std::uint32_t furniture, bool ok, bool clearable, std::uint32_t nowMs) {
		if (rule_ == Rule::kOff) {
			return {};
		}
		++counts_.calls;
		Run* run = Find(process);
		if (ok) {
			if (run != nullptr) {
				*run = Run{};
			}
			return {};
		}
		++counts_.falses;
		if (run == nullptr || run->furniture != furniture || nowMs - run->lastMs > kGapMs) {
			run = run != nullptr ? run : Take(nowMs);
			*run = Run{process, furniture, nowMs, nowMs, 0, false};
		}
		run->lastMs = nowMs;
		++run->count;
		const Outcome outcome{Verdict::kNone, nowMs - run->firstMs, run->count};
		counts_.longestMs = outcome.ms > counts_.longestMs ? outcome.ms : counts_.longestMs;
		if (outcome.ms <= kLimitMs) {
			return outcome;
		}
		const bool firstPast = !run->passed;
		counts_.passed += firstPast ? 1 : 0;
		run->passed = true;
		if (now_ == Rule::kGiveUp && clearable) {
			++counts_.gaveUp;
			*run = Run{};
			return {Verdict::kGiveUp, outcome.ms, outcome.count};
		}
		return {firstPast ? Verdict::kPassed : Verdict::kNone, outcome.ms, outcome.count};
	}

	// Actors past the limit and still asking (seen within the gap).
	std::uint32_t StuckNow(std::uint32_t nowMs) const {
		std::uint32_t n = 0;
		for (const Run& run : runs_) {
			n += run.process != 0 && run.passed && nowMs - run.lastMs <= kGapMs ? 1 : 0;
		}
		return n;
	}

	// The longest run still asking.
	std::uint32_t LongestNowMs(std::uint32_t nowMs) const {
		std::uint32_t longest = 0;
		for (const Run& run : runs_) {
			const std::uint32_t ms = run.lastMs - run.firstMs;
			longest = run.process != 0 && nowMs - run.lastMs <= kGapMs && ms > longest ? ms : longest;
		}
		return longest;
	}

	std::size_t Used() const {
		std::size_t n = 0;
		for (const Run& run : runs_) {
			n += run.process != 0 ? 1 : 0;
		}
		return n;
	}

	Rule Now() const { return now_; }
	const Counts& Total() const { return counts_; }

private:
	struct Run {
		std::uint32_t process = 0;  // 0: a free slot
		std::uint32_t furniture = 0;
		std::uint32_t firstMs = 0;
		std::uint32_t lastMs = 0;
		std::uint32_t count = 0;
		bool passed = false;
	};

	Run* Find(std::uint32_t process) {
		for (Run& run : runs_) {
			if (run.process == process) {
				return &run;
			}
		}
		return nullptr;
	}

	// A free slot, else the one seen longest ago.
	Run* Take(std::uint32_t nowMs) {
		Run* oldest = &runs_[0];
		for (Run& run : runs_) {
			if (run.process == 0) {
				return &run;
			}
			oldest = nowMs - run.lastMs > nowMs - oldest->lastMs ? &run : oldest;
		}
		return oldest;
	}

	Rule rule_ = Rule::kOff;
	Rule now_ = Rule::kOff;
	Counts counts_;
	Run runs_[kSlots];
};

// Every path setup of the wander 0x006384B0, by the address it returns to (read 2026-11-30 in the bytes; the branches
// by tes4decomp's HighProcess::ProcessWander): the furniture branch's marker 0x006388D2 (the one the give-up acts at),
// the object branch's three 0x00639254 (a furniture marker), 0x0063926C (the furniture itself), 0x006392B4 (an object
// not furniture), the outdoor random point 0x00639599 and the indoor point 0x0063968F. Each follows a write of the
// frame's decision byte 0x00B3B935; a false return leaves it held for the frame. Counted per site so a run tells which
// branch holds the decision (found 2026-11-30 in Anvil's harbour: none at 0x006388D2 while 7.4 - 8 wander searches a
// frame came after the decision).
constexpr std::uint32_t kSites[] = {0x006388D2, 0x00639254, 0x0063926C, 0x006392B4, 0x00639599, 0x0063968F};
constexpr std::size_t kSiteCount = sizeof(kSites) / sizeof(kSites[0]);

// The site's index, or kSiteCount for a call from anywhere else.
constexpr std::size_t SiteOf(std::uint32_t returnAddress) {
	for (std::size_t i = 0; i < kSiteCount; ++i) {
		if (kSites[i] == returnAddress) {
			return i;
		}
	}
	return kSiteCount;
}

struct SiteCounts {
	std::uint32_t calls[kSiteCount] = {};
	std::uint32_t falses[kSiteCount] = {};
};

// "site calls/false ..." for the sites called in a window, a frame's share each.
inline int FormatSites(const SiteCounts& now, const SiteCounts& last, std::uint32_t frames, char* out, std::size_t size) {
	const double f = frames != 0 ? static_cast<double>(frames) : 1.0;
	int at = std::snprintf(out, size, "Route: wander path setups by site (a frame):");
	bool any = false;
	for (std::size_t i = 0; i < kSiteCount && at > 0 && static_cast<std::size_t>(at) < size; ++i) {
		const std::uint32_t calls = now.calls[i] - last.calls[i];
		if (calls == 0) {
			continue;
		}
		any = true;
		at += std::snprintf(out + at, size - static_cast<std::size_t>(at), " %08X %.2f, %.2f false;", static_cast<unsigned>(kSites[i]),
		                    static_cast<double>(calls) / f, static_cast<double>(now.falses[i] - last.falses[i]) / f);
	}
	if (!any && at > 0 && static_cast<std::size_t>(at) < size) {
		at += std::snprintf(out + at, size - static_cast<std::size_t>(at), " none");
	}
	return at;
}

// The outdoor random point's setups (the site 0x00639599): after a true one the wander sets its delay to 0 when the
// actor stands within 50 units of the point (tes4decomp ProcessWander, `GetDistanceFromPoint(pointB) < 50.0`), so the
// same actor decides again the next frame. Counted by that test, with the last actor and its distance, to see whether
// that is the actor holding the decision in Anvil's harbour.
constexpr float kNearPoint = 50.0f;

struct PointCounts {
	std::uint32_t nearCount = 0;  // the actor within kNearPoint of the point
	std::uint32_t farCount = 0;
	std::uint32_t lastActor = 0;  // reference form ids
	std::uint32_t lastBase = 0;
	float lastDistance = 0.0f;
};

inline void NotePoint(PointCounts& c, float dx, float dy, float dz, std::uint32_t actor, std::uint32_t base) {
	const float d2 = dx * dx + dy * dy + dz * dz;
	(d2 < kNearPoint * kNearPoint ? c.nearCount : c.farCount) += 1;
	c.lastActor = actor;
	c.lastBase = base;
	c.lastDistance = d2 > 0.0f ? __builtin_sqrtf(d2) : 0.0f;
}

inline int FormatPoint(const PointCounts& now, const PointCounts& last, char* out, std::size_t size) {
	return std::snprintf(out, size,
	                     "Route: wander outdoor point - %u setups with the actor within %.0f units of its point, %u farther; the last: actor "
	                     "%08X (base %08X) %.1f units from it",
	                     static_cast<unsigned>(now.nearCount - last.nearCount), static_cast<double>(kNearPoint), static_cast<unsigned>(now.farCount - last.farCount),
	                     static_cast<unsigned>(now.lastActor), static_cast<unsigned>(now.lastBase), static_cast<double>(now.lastDistance));
}

inline Counts Window(const Counts& now, const Counts& last) {
	Counts w;
	w.calls = now.calls - last.calls;
	w.falses = now.falses - last.falses;
	w.passed = now.passed - last.passed;
	w.gaveUp = now.gaveUp - last.gaveUp;
	w.longestMs = now.longestMs;  // since the start
	return w;
}

// The summary line for a window of `frames` frames.
inline int FormatSummary(const Counts& w, Rule rule, std::uint32_t frames, std::uint32_t stuckNow, std::uint32_t longestNowMs, char* out,
                         std::size_t size) {
	const double f = frames != 0 ? static_cast<double>(frames) : 1.0;
	return std::snprintf(out, size,
	                     "Route: wander give-up (%s) - %.2f path setups a frame at the furniture branch, %.2f of them false; "
	                     "%u runs past the %.1f s limit, %u choices given up; %u actors stuck now, the longest run now %.1f s, since the start %.1f s",
	                     RuleName(rule), static_cast<double>(w.calls) / f, static_cast<double>(w.falses) / f, static_cast<unsigned>(w.passed),
	                     static_cast<double>(kLimitMs) / 1000.0, static_cast<unsigned>(w.gaveUp), static_cast<unsigned>(stuckNow),
	                     static_cast<double>(longestNowMs) / 1000.0, static_cast<double>(w.longestMs) / 1000.0);
}

// The line for one actor: past the limit and kept, or given up.
inline int FormatActor(Verdict verdict, std::uint32_t refId, std::uint32_t baseId, std::uint32_t furnitureId, std::uint32_t ms, std::uint32_t count,
                       char* out, std::size_t size) {
	const double seconds = static_cast<double>(ms) / 1000.0;
	if (verdict == Verdict::kGiveUp) {
		return std::snprintf(out, size, "Route: wander give-up - actor %08X (base %08X) gives up its furniture %08X after %.1f s (%u tries) without a path",
		                     static_cast<unsigned>(refId), static_cast<unsigned>(baseId), static_cast<unsigned>(furnitureId), seconds,
		                     static_cast<unsigned>(count));
	}
	return std::snprintf(out, size, "Route: wander give-up - actor %08X (base %08X) has had no path to its furniture %08X for %.1f s (%u tries); kept",
	                     static_cast<unsigned>(refId), static_cast<unsigned>(baseId), static_cast<unsigned>(furnitureId), seconds,
	                     static_cast<unsigned>(count));
}

}  // namespace obng::plugin::wander_give_up
