#pragma once
// [Route] OwnerScanHint: TESTopic::GetOwnerTopic 0x0052F690 answered from the topic the last call found, during the
// data load.
//
// The game's walk (read 2026-12-07, bytes at 0x0052F690, tes4decomp TESTopic.cpp): for each topic of the data handler's
// topic list (nodes {topic, next} from handler + 0x7C, up to the first node without a topic) it asks the topic
// (0x0052F5D0, GetInfoByID(info's id, false): its quests' info arrays in order, the first entry with that id) and
// returns the topic when that entry is the info itself; null when no topic does. A walk over every topic.
// TESTopicInfo::ClearData 0x00530DB0 calls it (at 0x00530DEC) for each info that has a slot index, to take the info
// out of its topic - and TESDataHandler::ConstructObject 0x0044DCF0 runs ClearData on every record that overrides a
// form already loaded, so a load order with many INFO overrides walks the whole list for each of them.
//
// The hint: the records of one topic come after one another in a plugin, so the topic the previous call found is
// nearly always the answer. It is asked first with the game's own per-topic test; when it holds the info, that is the
// answer, else the game's walk runs and its answer becomes the next hint.
//
// Identical when an info is held by at most one topic: then the walk's first match is the only match and any topic
// that passes the per-topic test is it. Why an info is in at most one topic (derived from the read code, not proved
// over every path): an info enters a topic's array only through TESTopic::InsertInfo 0x0052FD20 (the loader's call),
// and a record that is loaded a second time first goes through ConstructObject's ClearData, which takes it out of
// the topic holding it (by this very function) and InitializeData, which gives it the slot index 0xFFFF again. Mode 3
// runs the walk on every call and counts the calls where the hint would have answered differently.
//
// The hint is used only while the data handler is loading its files (its flag at +0xCD7, bLoadingFiles, set at
// 0x0044F72C and cleared at 0x0044F785 in TESDataHandler::Load 0x0044F3D0): outside it every call is the game's
// walk and the hint is dropped, so a topic that is freed after the load is never held in the hint.

#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "StartupModeLogic.h"

namespace obng::plugin::owner_scan_hint {

using Handle = std::uint32_t;  // a topic or an info as the engine holds it (an address)

struct Counts {
	std::uint64_t calls = 0;       // calls during the load
	std::uint64_t hits = 0;        // answered by the hint
	std::uint64_t walks = 0;       // answered by the game's walk (during the load)
	std::uint64_t outside = 0;     // calls outside the load: the game's walk
	std::uint64_t compared = 0;    // check: calls where the hint held the info and was held against the walk
	std::uint64_t mismatches = 0;  // of them with another answer
	std::uint64_t ticks = 0;       // clock ticks in all calls
	std::uint64_t longest = 0;
};

class State {
public:
	Handle hint = 0;
	Counts counts;
};

// What GetOwnerTopic answers for `info`. holds(topic, info) is the game's per-topic test (0x0052F5D0), walk(info) the
// game's function itself; both are only called as the mode and the situation need them.
template <class Holds, class Walk>
Handle Answer(State& state, startup_mode::Mode mode, bool loading, Handle info, Holds holds, Walk walk) {
	using startup_mode::Mode;
	Counts& c = state.counts;
	if (!loading) {
		state.hint = 0;  // after the load a topic may be freed: no topic is held past it
		++c.outside;
		return walk(info);
	}
	++c.calls;
	if (mode == Mode::On) {
		if (state.hint != 0 && holds(state.hint, info)) {
			++c.hits;
			return state.hint;
		}
		++c.walks;
		state.hint = walk(info);
		return state.hint;
	}
	const Handle walked = walk(info);
	++c.walks;
	if (mode == Mode::Check && state.hint != 0 && holds(state.hint, info)) {
		++c.compared;
		c.mismatches += state.hint != walked ? 1 : 0;
	}
	state.hint = mode == Mode::Check ? walked : 0;
	return walked;
}

inline int FormatSummary(const Counts& c, const char* mode, double ticksPerMs, char* out, std::size_t size) {
	const double ms = ticksPerMs > 0.0 ? static_cast<double>(c.ticks) / ticksPerMs : 0.0;
	const double longest = ticksPerMs > 0.0 ? static_cast<double>(c.longest) / ticksPerMs : 0.0;
	const double rate = c.calls != 0 ? 100.0 * static_cast<double>(c.hits) / static_cast<double>(c.calls) : 0.0;
	return std::snprintf(out, size,
	                     "Route: owner scan hint (%s) - %llu calls in the load: %llu answered by the hint (%.1f %%), %llu by the game's walk, %llu "
	                     "outside the load; compared %llu, other answers %llu; %.2f ms in all (the longest %.2f ms)",
	                     mode, static_cast<unsigned long long>(c.calls), static_cast<unsigned long long>(c.hits), rate,
	                     static_cast<unsigned long long>(c.walks), static_cast<unsigned long long>(c.outside),
	                     static_cast<unsigned long long>(c.compared), static_cast<unsigned long long>(c.mismatches), ms, longest);
}

}  // namespace obng::plugin::owner_scan_hint
