#pragma once
// [Log] CrashReport: what a crash's lines in OBNG.log say and who gets the crash afterwards, over plain values
// (CrashReport.cpp holds the Win32 part). The names follow OBVR's core/CrashReport.h; the codes are ntstatus.h's.
//
// The way on. A process has one filter for unhandled exceptions, and each one set replaces the last. OBNG's is set
// when the plugin loads, so a crash of the first loading screen has its report, and once more at the first update
// step: by then a plugin loaded later may have set its own over it, and the game's C runtime has (0x00992800, seen in
// a run without OBVR; it ends the process at a C++ exception). That later one may call the filter it replaced, which
// is OBNG's again. So a thread that comes a second time goes to the filter from before OBNG, a third time to nobody.

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::plugin::crash_report {

constexpr const char* ExceptionName(std::uint32_t code) {
	switch (code) {
	case 0xC0000005: return "access violation";
	case 0xC0000006: return "in-page error";
	case 0xC000001D: return "illegal instruction";
	case 0xC000008C: return "array bounds exceeded";
	case 0xC000008E: return "float divide by zero";
	case 0xC0000090: return "float invalid operation";
	case 0xC0000094: return "integer divide by zero";
	case 0xC0000096: return "privileged instruction";
	case 0xC00000FD: return "stack overflow";
	case 0xC0000374: return "heap corruption";
	case 0xC0000409: return "stack buffer overrun";
	case 0xE06D7363: return "C++ exception";
	case 0x80000003: return "breakpoint";
	default: return "exception";
	}
}

// The exception's name; for an access violation also what it did and where. EXCEPTION_RECORD's first parameter is
// 0 for a read, 1 for a write and 8 for an execute, the second the address (MSDN).
inline int DescribeException(std::uint32_t code, std::uint32_t parameters, std::uint32_t kind, std::uint32_t address, char* out, std::size_t size) {
	const char* const verb = kind == 0 ? "reading" : kind == 1 ? "writing" : kind == 8 ? "executing" : nullptr;
	if (code == 0xC0000005 && parameters >= 2 && verb != nullptr) {
		return std::snprintf(out, size, "%s %s %08X", ExceptionName(code), verb, address);
	}
	return std::snprintf(out, size, "%s", ExceptionName(code));
}

// ---- The stack ----
constexpr unsigned kBytesBefore = 7;  // the longest call instruction

// Whether the seven bytes before an address end in a call, as they do before a return address: E8 with its distance,
// or FF /2 with a register or a place in memory. A stack also holds texts whose bytes look like the game's addresses.
constexpr bool EndsInCall(const std::uint8_t (&b)[kBytesBefore]) {
	const auto takes = [&](unsigned length, std::uint8_t mode, bool sib) {
		const std::uint8_t modrm = b[kBytesBefore - length + 1];
		return b[kBytesBefore - length] == 0xFF && (modrm & 0xF8) == mode && ((modrm & 7) == 4) == sib;
	};
	return b[2] == 0xE8 || takes(2, 0xD0, false) || takes(2, 0xD0, true) || (takes(2, 0x10, false) && b[6] != 0x15) || takes(3, 0x10, true) ||
	       takes(3, 0x50, false) || takes(4, 0x50, true) || (b[1] == 0xFF && b[2] == 0x15) || takes(6, 0x90, false) || takes(7, 0x90, true) ||
	       (b[0] == 0xFF && b[1] == 0x14 && (b[2] & 7) == 5);
}

// ---- Who reports, and who is next ----
constexpr unsigned kThreads = 8;  // threads that crash before the process has ended

enum class Task : std::uint8_t {
	kReport,  // the first crash: write it
	kWait,    // another thread's, while the first may still be writing: let it finish, the process ends after this one
	kNone,    // the chain has led back here
};

struct Turn {
	Task task = Task::kNone;
	unsigned visit = 0;  // how often this thread has been here before
};

struct Gate {
	std::atomic<std::uint32_t> threads[kThreads]{};
	unsigned visits[kThreads]{};  // each written by its own thread only
	std::atomic<bool> taken{false};
};

inline Turn Arrive(Gate& gate, std::uint32_t thread) {
	for (unsigned i = 0; i < kThreads; ++i) {
		std::uint32_t holder = 0;
		if (!gate.threads[i].compare_exchange_strong(holder, thread) && holder != thread) {
			continue;
		}
		const unsigned visit = gate.visits[i]++;
		return Turn{visit != 0 ? Task::kNone : gate.taken.exchange(true) ? Task::kWait : Task::kReport, visit};
	}
	return Turn{Task::kNone, kThreads};
}

// The filter a visit goes on to, 0 for none: `late` was found over OBNG's at the first update step, `early` was there
// when the plugin loaded.
constexpr std::uintptr_t Next(unsigned visit, std::uintptr_t late, std::uintptr_t early) {
	if (visit == 0) {
		return late != 0 ? late : early;
	}
	return visit == 1 && late != 0 ? early : 0;
}

}  // namespace obng::plugin::crash_report
