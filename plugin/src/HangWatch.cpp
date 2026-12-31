#include "HangWatch.h"

#include <windows.h>

#include <tlhelp32.h>
#include <mmsystem.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "StepHooks.h"
#include "engine/diagnostics/HangWatchLogic.h"
#include "engine/diagnostics/LoaderCountsLogic.h"

#pragma comment(lib, "winmm.lib")  // timeBeginPeriod: the hitch watch wakes every millisecond

namespace obng::plugin {

namespace {

namespace hw = obng::engine::diagnostics::hang_watch;
namespace loader = obng::engine::diagnostics::loader_counts;

constexpr unsigned kLocks = 48, kThreads = 96, kWords = 1536, kCodeWords = 28;

struct Lock {
	const char* name;
	const CRITICAL_SECTION* section;
};

struct Captured {
	DWORD id;
	UInt32 eip, esp;
	unsigned count;
	UInt32 words[kWords];
};

LogFn g_log = nullptr;
Lock g_locks[kLocks];
std::atomic<unsigned> g_lockCount{0};
std::atomic<unsigned long long> g_steps{0};
Captured g_capture;  // the watch thread's only
UInt32 g_stallMs = hw::kStallMs;  // [Probe] HangWatchMs

// The hitch watch's ([Probe] HitchWatch=<ms>): when the last step began (QueryPerformanceCounter) and on which thread.
std::atomic<long long> g_stepTick{0};
std::atomic<DWORD> g_mainThread{0};

void Step() {
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	g_stepTick.store(now.QuadPart, std::memory_order_relaxed);
	if (g_mainThread.load(std::memory_order_relaxed) == 0) {
		g_mainThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
	}
	g_steps.fetch_add(1, std::memory_order_relaxed);
}

// The thread held still for the read of its registers and stack; nothing here allocates or takes a lock of the
// process, since the held thread may own any of them.
bool Capture(DWORD id, Captured& out) {
	const HANDLE thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, id);
	if (thread == nullptr) {
		return false;
	}
	bool ok = false;
	if (SuspendThread(thread) != static_cast<DWORD>(-1)) {
		CONTEXT context;
		std::memset(&context, 0, sizeof(context));
		context.ContextFlags = CONTEXT_CONTROL;
		if (GetThreadContext(thread, &context)) {
			out.id = id;
			out.eip = context.Eip;
			out.esp = context.Esp;
			out.count = 0;
			MEMORY_BASIC_INFORMATION info;
			UInt32 at = context.Esp & ~3u;
			while (out.count < kWords && VirtualQuery(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(at)), &info, sizeof(info)) != 0
			       && info.State == MEM_COMMIT && (info.Protect & (PAGE_READWRITE | PAGE_READONLY | PAGE_EXECUTE_READWRITE)) != 0
			       && (info.Protect & PAGE_GUARD) == 0) {
				const UInt32 end = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(info.BaseAddress)) + static_cast<UInt32>(info.RegionSize);
				for (; at < end && out.count < kWords; at += 4) {
					out.words[out.count++] = *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(at));
				}
			}
			ok = true;
		}
		ResumeThread(thread);
	}
	CloseHandle(thread);
	return ok;
}

// A code address as "module+offset" (the game's own as the address); false for a word that is no code.
bool Describe(UInt32 word, char* out, std::size_t size) {
	if (hw::InExeCode(word)) {
		std::snprintf(out, size, "%08X", word);
		return true;
	}
	if (word < 0x10000) {
		return false;
	}
	MEMORY_BASIC_INFORMATION info;
	if (VirtualQuery(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(word)), &info, sizeof(info)) == 0 || info.Type != MEM_IMAGE
	    || (info.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) == 0) {
		return false;
	}
	char path[MAX_PATH];
	const HMODULE module = static_cast<HMODULE>(info.AllocationBase);
	if (module == GetModuleHandleA(nullptr) || GetModuleFileNameA(module, path, sizeof(path)) == 0) {
		return false;
	}
	const char* name = std::strrchr(path, '\\');
	std::snprintf(out, size, "%s+%X", name != nullptr ? name + 1 : path, word - static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(module)));
	return true;
}

void LogThread(const Captured& thread) {
	char line[1400], one[80];
	int at = 0;
	if (!Describe(thread.eip, one, sizeof(one))) {
		std::snprintf(one, sizeof(one), "%08X", thread.eip);
	}
	at += std::snprintf(line, sizeof(line), "Probe: hang watch - thread %lu at %s, code addresses on its stack (stale ones among them):",
	                    static_cast<unsigned long>(thread.id), one);
	unsigned shown = 0;
	UInt32 last = 0;
	for (unsigned i = 0; i < thread.count && shown < kCodeWords && at > 0 && static_cast<std::size_t>(at) < sizeof(line) - 90; ++i) {
		if (thread.words[i] == last || !Describe(thread.words[i], one, sizeof(one))) {
			continue;
		}
		last = thread.words[i];
		at += std::snprintf(line + at, sizeof(line) - at, " %s", one);
		++shown;
	}
	g_log("%s", line);
}

void WriteLocksAndThreads(Captured& capture);

// The clock on the wall, to set beside what a player writes about when it froze.
struct ClockText {
	char text[24];
	ClockText() {
		SYSTEMTIME t{};
		GetLocalTime(&t);
		std::snprintf(text, sizeof(text), "%04u-%02u-%02u %02u:%02u:%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
	}
};

bool ReadGameWord(UInt32 at, UInt32& out) {
	MEMORY_BASIC_INFORMATION info;
	const void* const place = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(at));
	if ((at & 3) != 0 || VirtualQuery(place, &info, sizeof(info)) == 0 || info.State != MEM_COMMIT || (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) {
		return false;
	}
	out = *static_cast<const volatile UInt32*>(place);
	return true;
}

// What a load waits for (LoaderCountsLogic.h). Read beside running threads: one reading is no exact picture.
void WriteLoaderCounts(const char* when) {
	loader::Counts counts;
	if (!loader::Read(&ReadGameWord, counts)) {
		g_log("Probe: hang watch - the loader's counts%s: not readable", when);
		return;
	}
	char line[700];
	loader::Describe(counts, line, sizeof(line));
	g_log("Probe: hang watch - the loader's counts%s: %s", when, line);
}

// Read beside the main thread, which stands still meanwhile: it is asked only when no step has come for the limit.
hw::Place PlaceNow() {
	const bool paused = Capture(g_mainThread.load(std::memory_order_relaxed), g_capture) && hw::InLoopPause(g_capture.words, g_capture.count);
	UInt32 tiles = 0, loading = 0;
	const bool loadingMenu = ReadGameWord(hw::kMenuTiles, tiles) && tiles != 0 && ReadGameWord(tiles + hw::kLoadingTile, loading) && loading != 0;
	return hw::PlaceOf(paused, loadingMenu);
}

void Dump(hw::Entry entry, unsigned long long steps, unsigned long long standsMs) {
	g_log("Probe: hang watch - %s: no update step for %.1f seconds, %s (the count stands at %llu); the loader's counts, the locks' holders, then every thread",
	      ClockText().text, static_cast<double>(standsMs) / 1000.0, entry == hw::Entry::Load ? "in a loading screen" : "no loading screen", steps);
	WriteLoaderCounts("");
	WriteLocksAndThreads(g_capture);
	Sleep(1000);
	WriteLoaderCounts(" a second later");
	g_log("Probe: hang watch - the update steps %s", g_steps.load(std::memory_order_relaxed) == steps ? "still stand" : "have gone on");
}

// The known locks that are held, then every other thread's place (each held still for its read, one after the other).
void WriteLocksAndThreads(Captured& capture) {
	const unsigned locks = g_lockCount.load(std::memory_order_acquire);
	for (unsigned i = 0; i < locks; ++i) {
		const CRITICAL_SECTION* section = g_locks[i].section;
		if (section->OwningThread != nullptr || section->LockCount != -1) {
			g_log("Probe: hang watch - lock %s (%08X): held by thread %lu, entered %ld times, lock count %ld", g_locks[i].name,
			      static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(section)),
			      static_cast<unsigned long>(reinterpret_cast<std::uintptr_t>(section->OwningThread)), section->RecursionCount, section->LockCount);
		}
	}
	const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
	if (snapshot == INVALID_HANDLE_VALUE) {
		g_log("Probe: hang watch - no thread list");
		return;
	}
	DWORD ids[kThreads];
	unsigned count = 0;
	THREADENTRY32 entry;
	entry.dwSize = sizeof(entry);
	for (BOOL more = Thread32First(snapshot, &entry); more && count < kThreads; more = Thread32Next(snapshot, &entry)) {
		if (entry.th32OwnerProcessID == GetCurrentProcessId() && entry.th32ThreadID != GetCurrentThreadId()) {
			ids[count++] = entry.th32ThreadID;
		}
	}
	CloseHandle(snapshot);
	for (unsigned i = 0; i < count; ++i) {
		if (Capture(ids[i], capture)) {
			LogThread(capture);
		}
	}
	g_log("Probe: hang watch - %u threads written", count);
}

// ---- [Probe] HitchWatch=<ms>: where the main thread stands in a step that takes longer than that ----
// A thread of its own looks every millisecond how long ago the last update step began; past the threshold it reads
// the main thread's place (held still for the read, as the hang watch does) until the next step begins, and writes
// the step's samples then. Only long steps are touched, so the watch does not lengthen the others.
// [Probe] HitchWatchFrom=<ms> (under the threshold) reads every step from that age on and still writes the long
// ones only: what a long step did in its first milliseconds, at the price of every step being read.
struct HitchSample {
	UInt32 tenthMs;  // since the step began
	UInt32 eip;
	UInt32 code[hw::kHitchCodeWords];
	unsigned codeCount;
	DWORD holders[kLocks];
	// The first known lock another thread holds, and that thread's place at the same moment.
	DWORD holder;
	UInt32 holderEip;
	UInt32 holderCode[hw::kHitchCodeWords];
	unsigned holderCount;
};

HitchSample g_hitch[hw::kHitchSamples];  // the hitch thread's only
Captured g_hitchCapture;
Captured g_holderCapture;
double g_ticksPerMs = 10000.0;
UInt32 g_hitchMs = 0;
UInt32 g_hitchFromMs = 0;  // [Probe] HitchWatchFrom: samples are taken from this age of a step on (the threshold when not set)
UInt32 g_hitchAllMs = 0;   // [Probe] HitchWatchAll: a step that reaches this age gets every thread's place written, once
constexpr unsigned kMostAllDumps = 24;

// A cheap first look, then the module check: the words kept are code addresses (stale ones among them).
unsigned KeepCodeWords(const Captured& thread, UInt32* code) {
	char one[80];
	UInt32 last = 0;
	unsigned count = 0;
	for (unsigned i = 0; i < thread.count && count < hw::kHitchCodeWords; ++i) {
		const UInt32 word = thread.words[i];
		if (word == last || !hw::MayBeCode(word, thread.esp) || (!hw::InExeCode(word) && !Describe(word, one, sizeof(one)))) {
			continue;
		}
		last = word;
		code[count++] = word;
	}
	return count;
}

// A sample's place as text: the instruction pointer, then the code addresses of the stack.
int WritePlace(char* line, std::size_t size, int at, UInt32 eip, const UInt32* code, unsigned count) {
	char one[80];
	if (!Describe(eip, one, sizeof(one))) {
		std::snprintf(one, sizeof(one), "%08X", eip);
	}
	at += std::snprintf(line + at, size - at, " at %s <-", one);
	for (unsigned i = 0; i < count && static_cast<std::size_t>(at) < size - 200; ++i) {
		if (Describe(code[i], one, sizeof(one))) {
			at += std::snprintf(line + at, size - at, " %s", one);
		}
	}
	return at;
}

void WriteHitch(unsigned long long step, long long beganTick, long long nextTick, unsigned count) {
	g_log("Probe: hitch watch - step %llu took %.1f ms (began at tick %lld): %u samples of the main thread", step,
	      static_cast<double>(nextTick - beganTick) / g_ticksPerMs, beganTick, count);
	const unsigned locks = g_lockCount.load(std::memory_order_acquire);
	for (unsigned s = 0; s < count; ++s) {
		const HitchSample& sample = g_hitch[s];
		char line[1200];
		int at = std::snprintf(line, sizeof(line), "Probe: hitch watch -   +%.1f ms", sample.tenthMs / 10.0);
		at = WritePlace(line, sizeof(line), at, sample.eip, sample.code, sample.codeCount);
		for (unsigned i = 0; i < locks && static_cast<std::size_t>(at) < sizeof(line) - 120; ++i) {
			if (sample.holders[i] != 0) {
				at += std::snprintf(line + at, sizeof(line) - at, " | %s held by thread %lu", g_locks[i].name, static_cast<unsigned long>(sample.holders[i]));
			}
		}
		g_log("%s", line);
		if (sample.holder != 0) {
			at = std::snprintf(line, sizeof(line), "Probe: hitch watch -     the holder, thread %lu,", static_cast<unsigned long>(sample.holder));
			WritePlace(line, sizeof(line), at, sample.holderEip, sample.holderCode, sample.holderCount);
			g_log("%s", line);
		}
	}
}

DWORD WINAPI WatchHitches(void*) {
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	timeBeginPeriod(1);
	unsigned count = 0, written = 0, allDumps = 0;
	unsigned long long hitchStep = 0, allStep = 0;
	long long hitchTick = 0;
	for (;;) {
		Sleep(1);
		const unsigned long long steps = g_steps.load(std::memory_order_relaxed);
		const long long tick = g_stepTick.load(std::memory_order_relaxed);
		if (count != 0 && steps != hitchStep) {
			if (written < hw::kMaxHitches && static_cast<double>(tick - hitchTick) / g_ticksPerMs >= static_cast<double>(g_hitchMs)) {
				WriteHitch(hitchStep, hitchTick, tick, count);
				++written;
			}
			count = 0;
		}
		LARGE_INTEGER now;
		QueryPerformanceCounter(&now);
		const double sinceMs = static_cast<double>(now.QuadPart - tick) / g_ticksPerMs;
		const DWORD main = g_mainThread.load(std::memory_order_relaxed);
		if (g_hitchAllMs != 0 && steps != 0 && steps != allStep && sinceMs >= static_cast<double>(g_hitchAllMs) && allDumps < kMostAllDumps) {
			allStep = steps;
			++allDumps;
			g_log("Probe: hitch watch - step %llu is %.1f ms old (began at tick %lld): the locks' holders, then every thread", steps, sinceMs, tick);
			WriteLocksAndThreads(g_holderCapture);  // the hitch thread's own buffer
		}
		if (!hw::SampleNow(steps, sinceMs, g_hitchFromMs, count) || main == 0 || !Capture(main, g_hitchCapture)) {
			continue;
		}
		if (count == 0) {
			hitchStep = steps;
			hitchTick = tick;
		}
		HitchSample& sample = g_hitch[count++];
		sample.tenthMs = static_cast<UInt32>(sinceMs * 10.0);
		sample.eip = g_hitchCapture.eip;
		sample.codeCount = KeepCodeWords(g_hitchCapture, sample.code);
		const unsigned locks = g_lockCount.load(std::memory_order_acquire);
		sample.holder = 0;
		for (unsigned i = 0; i < locks; ++i) {
			sample.holders[i] = static_cast<DWORD>(reinterpret_cast<std::uintptr_t>(g_locks[i].section->OwningThread));
			if (sample.holder == 0 && sample.holders[i] != 0 && sample.holders[i] != main) {
				sample.holder = sample.holders[i];
			}
		}
		// What the thread that holds a known lock does meanwhile (a moment after the main thread's read).
		if (sample.holder != 0 && Capture(sample.holder, g_holderCapture)) {
			sample.holderEip = g_holderCapture.eip;
			sample.holderCount = KeepCodeWords(g_holderCapture, sample.holderCode);
		} else {
			sample.holder = 0;
		}
	}
}

DWORD WINAPI Watch(void*) {
	hw::State state;
	const DWORD everyMs = g_stallMs < 2000 ? g_stallMs / 2 + 1 : 1000;
	for (;;) {
		Sleep(everyMs);
		const unsigned long long steps = g_steps.load(std::memory_order_relaxed), now = GetTickCount64();
		const hw::Seen seen = hw::See(state, steps, now, g_stallMs);
		if (seen == hw::Seen::WentOn) {
			g_log("Probe: hang watch - %s: the game went on after %llu seconds", ClockText().text, state.lastedMs / 1000);
		} else if (seen == hw::Seen::Stands) {
			const hw::Entry entry = hw::Take(state, now, PlaceNow());
			if (entry != hw::Entry::None) {
				Dump(entry, steps, now - state.sinceMs);
			}
		}
	}
}

}  // namespace

bool DescribeCodeAddress(UInt32 word, char* out, std::size_t size) {
	return Describe(word, out, size);
}

void HangWatchLock(const char* name, const void* criticalSection) {
	const unsigned at = g_lockCount.load(std::memory_order_relaxed);
	if (at >= kLocks || criticalSection == nullptr) {
		return;
	}
	g_locks[at] = Lock{name, static_cast<const CRITICAL_SECTION*>(criticalSection)};
	g_lockCount.store(at + 1, std::memory_order_release);
}

void InstallHangWatch(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	g_hitchMs = GetPrivateProfileIntA("Probe", "HitchWatch", 0, iniPath);
	g_hitchFromMs = GetPrivateProfileIntA("Probe", "HitchWatchFrom", static_cast<int>(g_hitchMs), iniPath);
	g_hitchFromMs = g_hitchMs != 0 && g_hitchFromMs == 0 ? 1 : g_hitchFromMs;
	g_hitchAllMs = g_hitchMs != 0 ? GetPrivateProfileIntA("Probe", "HitchWatchAll", 0, iniPath) : 0;
	if (GetPrivateProfileIntA("Probe", "HangWatch", 0, iniPath) != 1 && g_hitchMs == 0) {
		return;
	}
	g_log = log;
	g_stallMs = GetPrivateProfileIntA("Probe", "HangWatchMs", static_cast<int>(hw::kStallMs), iniPath);
	HangWatchLock("FaceGen's model cache 0x00B39C00", reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x00B39C00)));
	HangWatchLock("FaceGen's data 0x00B39C80", reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x00B39C80)));
	HangWatchLock("the texture map 0x00B35380", reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x00B35380)));
	HangWatchLock("the heap 0x00B32B80", reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x00B32B80)));
	// TESSaveLoadGame::SaveGameCriticalSection: a changed form's load from its buffer and its unload into it.
	HangWatchLock("the save game lock 0x00B33B80", reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x00B33B80)));
	if (!AddStepHook(&Step, "the hang watch's step count", log)) {
		log("Probe: hang watch - no step hook; not watching");
		return;
	}
	if (g_hitchMs != 0) {
		const HANDLE hitches = CreateThread(nullptr, 0, &WatchHitches, nullptr, 0, nullptr);
		if (hitches != nullptr) {
			CloseHandle(hitches);
			log("Probe: hitch watch - the main thread's place is written for every step longer than %u ms, at most %u steps", g_hitchMs, hw::kMaxHitches);
		}
	}
	const HANDLE thread = CreateThread(nullptr, 0, &Watch, nullptr, 0, nullptr);
	if (thread == nullptr) {
		log("Probe: hang watch - no thread; not watching");
		return;
	}
	CloseHandle(thread);
	log("Probe: hang watch - after %u ms without an update step the time, the loader's counts, every thread's place and the known locks' holders are "
	    "written: at most %u times in play, %u in a loading screen and %u more in one of %u seconds; not while the game pauses behind another window",
	    g_stallMs, hw::kMaxDumps, hw::kMaxDumps, hw::kMaxDumps, hw::kLongLoadMs / 1000);
}

}  // namespace obng::plugin
