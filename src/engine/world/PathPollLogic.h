#pragma once

#include <cstdint>

namespace obng::engine::path_poll {
using Handle = std::uint32_t;

struct State {
	Handle high, regular, current, status, worker;
};

enum class Result { Skipped, Ready, Advanced };

// Only the normal processing turn may dispatch an idle builder or service
// the high-priority queue. A path already running counts in the map.
constexpr bool Backlog(const State& s) {
	return s.high == 0 && s.regular > 1 && s.current && s.status == 1 && s.worker;
}

// The original high list may synchronously finish, cancel, or replace a
// path. Read its result afresh. Keep no manager or path across turns.
template <class Port>
Result HighThenPoll(Port& p, Handle process, Handle deltaBits, Handle sleeping, bool advance) {
	const Handle before = p.Manager();
	p.High(process, deltaBits, sleeping);
	if (!before || before != p.Manager() || (sleeping & 0xFFu)) return Result::Skipped;
	const auto state = p.Queues(before);
	if (!Backlog(state) || !p.Completed(state.worker)) return Result::Skipped;
	if (!advance) return Result::Ready;
	p.Update(before);
	return Result::Advanced;
}

}  // namespace obng::engine::path_poll
