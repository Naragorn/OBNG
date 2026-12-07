#pragma once
// [Probe] CancelWaits: the main thread's waits in the IO manager's cancel (prior art: OblivionPerfFix's
// HeadCancelNoWait, knowledge/remastered-perf-fix-prior-art.md 6).
//
// Read 2026-12-07 in Oblivion.exe 1.2.416 and tes4decomp (TESShared/IOManager.cpp:176): BSTaskManager::CancelTask
// 0x00432130 (__thiscall(manager, task), RET 4) switches a task to canceled by its state at +0xC: pending, queued or
// completed at once; while it is running (3) or finishing (4) it polls `Sleep(1)` (`push 1; call ebx` at 0x004321B0 and
// 0x004321C0, EBX loaded from the import 0x00A280DC at 0x00432147). A reference whose 3D is set while it is still queued
// (Set3D 0x004E0F80 -> CancelReference 0x00439DC0 -> CancelTask(QueuedReference) -> QueuedReference::Cancel 0x00439B90
// -> QueuedFile::Cancel 0x004392E0) cancels each child file the same way, so the main thread can sit in that poll
// while the IO thread builds an NPC's head (QueuedHead::Run 0x00435300). Sleep(1) lasts a timer tick, about 15.6 ms at
// the default resolution (derived). How often it happens in 1.2.416: unknown; this probe counts and times it.
//
// The probe: CancelTask's entry keeps a frame per call (the task's type: its vtable), the EBX load reads OBNG's cell
// instead of the import, so each of the poll's sleeps is timed and given to the innermost cancel. Per window, the main
// thread's cancels that slept, by task type (named from the EXE's RTTI), and the other threads' as one count.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace obng::plugin::cancel_wait {

constexpr bool Enabled(int value) { return value == 1; }

// One cancel's sleeps in the poll.
struct Wait {
	std::uint32_t sleeps = 0;
	std::uint64_t ticks = 0;
};

// A cancel in progress on a thread; cancels nest (a reference's cancel cancels its children).
struct Frame {
	std::uint32_t type = 0;  // the task's vtable
	Wait wait;
	Frame* outer = nullptr;
};

struct Stack {
	Frame* top = nullptr;
};

inline void Enter(Stack& stack, Frame& frame, std::uint32_t type) {
	frame.type = type;
	frame.wait = Wait{};
	frame.outer = stack.top;
	stack.top = &frame;
}

inline void Leave(Stack& stack, Frame& frame) { stack.top = frame.outer; }

// A sleep of the poll belongs to the innermost cancel; one outside every cancel to none.
inline void Slept(Stack& stack, std::uint64_t ticks) {
	if (stack.top == nullptr) {
		return;
	}
	++stack.top->wait.sleeps;
	stack.top->wait.ticks += ticks;
}

// The cancels that waited, of one task type (type 0: the types that found no row).
struct Row {
	std::uint32_t type = 0;
	std::uint64_t cancels = 0;
	std::uint64_t sleeps = 0;
	std::uint64_t ticks = 0;
	std::uint64_t longest = 0;
};

inline void Add(Row& row, const Wait& wait) {
	++row.cancels;
	row.sleeps += wait.sleeps;
	row.ticks += wait.ticks;
	row.longest = wait.ticks > row.longest ? wait.ticks : row.longest;
}

template <std::uint32_t N>
class Table {
public:
	// A cancel that slept, into its type's row; with the table full, the last row takes the rest as type 0.
	void Record(std::uint32_t type, const Wait& wait) {
		if (wait.sleeps == 0) {
			return;
		}
		for (std::uint32_t i = 0; i < count_; ++i) {
			if (rows_[i].type == type) {
				Add(rows_[i], wait);
				return;
			}
		}
		if (count_ < N) {
			rows_[count_].type = type;
			Add(rows_[count_++], wait);
			return;
		}
		rows_[N - 1].type = 0;
		Add(rows_[N - 1], wait);
	}

	Row Total() const {
		Row total;
		for (std::uint32_t i = 0; i < count_; ++i) {
			total.cancels += rows_[i].cancels;
			total.sleeps += rows_[i].sleeps;
			total.ticks += rows_[i].ticks;
			total.longest = rows_[i].longest > total.longest ? rows_[i].longest : total.longest;
		}
		return total;
	}

	void Clear() { *this = Table{}; }
	const Row* Rows() const { return rows_; }
	std::uint32_t Count() const { return count_; }

private:
	Row rows_[N] = {};
	std::uint32_t count_ = 0;
};

// The rows' indices by time, the longest first, ties in table order; at most `most`.
inline std::uint32_t Ranked(const Row* rows, std::uint32_t n, std::uint32_t* order, std::uint32_t most) {
	std::uint32_t taken = 0;
	while (taken < most && taken < n) {
		std::uint32_t best = n;
		for (std::uint32_t i = 0; i < n; ++i) {
			bool used = false;
			for (std::uint32_t j = 0; j < taken; ++j) {
				used = used || order[j] == i;
			}
			if (!used && (best == n || rows[i].ticks > rows[best].ticks)) {
				best = i;
			}
		}
		order[taken++] = best;
	}
	return taken;
}

// ".?AVQueuedHead@@" (a type descriptor's name) -> "QueuedHead".
inline void TypeName(const char* decorated, char* out, std::size_t size) {
	if (size == 0) {
		return;
	}
	if (decorated == nullptr || decorated[0] == '\0') {
		std::snprintf(out, size, "?");
		return;
	}
	const char* from = decorated;
	if (std::strncmp(from, ".?AV", 4) == 0 || std::strncmp(from, ".?AU", 4) == 0) {
		from += 4;
	}
	std::size_t length = std::strlen(from);
	if (length >= 2 && from[length - 1] == '@' && from[length - 2] == '@') {
		length -= 2;
	}
	std::snprintf(out, size, "%.*s", static_cast<int>(length), from);
}

// The summary line: the main thread's cancels that slept, by type (four at most, the longest first), and the other
// threads' as one count. `names` names the rows.
inline int FormatSummary(const Row* rows, std::uint32_t n, const char* const* names, const Row& others, double ticksPerMs, char* out, std::size_t size) {
	using ull = unsigned long long;
	const auto ms = [&](std::uint64_t ticks) { return ticksPerMs > 0.0 ? static_cast<double>(ticks) / ticksPerMs : 0.0; };
	Row total;
	for (std::uint32_t i = 0; i < n; ++i) {
		total.cancels += rows[i].cancels;
		total.sleeps += rows[i].sleeps;
		total.ticks += rows[i].ticks;
		total.longest = rows[i].longest > total.longest ? rows[i].longest : total.longest;
	}
	int at = 0;
	const auto put = [&](int written) {
		if (written > 0) {
			at += written;
		}
		return at >= 0 && static_cast<std::size_t>(at) < size;
	};
	if (total.cancels == 0) {
		put(std::snprintf(out, size, "Probe: cancel waits - the main thread waited in no cancel"));
	} else if (put(std::snprintf(out, size, "Probe: cancel waits - the main thread waited in %llu cancels (%llu sleeps, %.1f ms, the longest %.1f ms):",
	                             static_cast<ull>(total.cancels), static_cast<ull>(total.sleeps), ms(total.ticks), ms(total.longest)))) {
		std::uint32_t order[4] = {};
		const std::uint32_t shown = Ranked(rows, n, order, 4);
		for (std::uint32_t i = 0; i < shown && put(std::snprintf(out + at, size - static_cast<std::size_t>(at), "%s %s %llu / %.1f ms", i == 0 ? "" : ",",
		                                                        names[order[i]], static_cast<ull>(rows[order[i]].cancels), ms(rows[order[i]].ticks)));
		     ++i) {
		}
	}
	if (static_cast<std::size_t>(at) >= size) {
		return at;
	}
	if (others.cancels == 0) {
		put(std::snprintf(out + at, size - static_cast<std::size_t>(at), "; other threads in 0"));
	} else {
		put(std::snprintf(out + at, size - static_cast<std::size_t>(at), "; other threads in %llu (%.1f ms)", static_cast<ull>(others.cancels), ms(others.ticks)));
	}
	return at;
}

}  // namespace obng::plugin::cancel_wait
