#include "WavFill.h"

#include <windows.h>

#include <mmsystem.h>

#include <cstddef>
#include <cstring>

#include "BirdSoundProbe.h"
#include "Memory.h"
#include "engine/sound/WavFillLogic.h"

#pragma comment(lib, "winmm.lib")  // mmioAdvance, the function the game's loop calls through 0x00A282D0

namespace obng::plugin {

namespace {

namespace wf = obng::engine::sound::wav_fill;

// Read 2026-12-09 in Oblivion.exe 1.2.416 (objdump; tes4decomp AudioManager.cpp:443 FillBufferFromWavFile):
//   0x006AAFAC call [0x00A282E0]         mmioGetInfo(file, &info, 0), the info at ESP+0x64 afterwards
//   0x006AAFB2 xor edi,edi               the loop's count
//   0x006AAFB4 cmp [esp+0x30],edi        the data chunk's size
//   0x006AAFB8 jbe 0x006AB003
//   0x006AAFC0 ... 0x006AB001            the loop: info.pchNext [esp+0x80] against info.pchEndRead [esp+0x84],
//                                        mmioAdvance(file, &info, 0) through [0x00A282D0], one byte to [edi+ebx]
//   0x006AAFE0 jne 0x006AB0F1            mmioAdvance failed: the format freed, Unlock, mmioClose, return 0
//   0x006AB003                           Unlock, mmioClose; EDI is loaded anew at 0x006AB03B
// ESI is the file, EBX the buffer's locked memory. The patch takes the six bytes at 0x006AAFB2.
constexpr UInt32 kLoopHead = 0x006AAFB2;
constexpr UInt8 kLoopHeadBytes[] = {0x33, 0xFF, 0x39, 0x7C, 0x24, 0x30};
constexpr UInt32 kAfterLoop = 0x006AB003;
constexpr UInt32 kAdvanceFailed = 0x006AB0F1;
constexpr UInt8 kInfoAtEsp = 0x64, kSizeAtEsp = 0x30;
static_assert(offsetof(MMIOINFO, pchNext) == 0x1C && offsetof(MMIOINFO, pchEndRead) == 0x20, "MMIOINFO as the loop reads it: +0x80 and +0x84 from ESP");

LogFn g_log = nullptr;
bool g_on = false;
SRWLOCK g_lock = SRWLOCK_INIT;  // the counts: sounds are made on the main thread; the summary may read on another
wf::Counts g_counts;
unsigned long long g_ticks = 0, g_longest = 0;

struct MmioPort {
	HMMIO file;
	MMIOINFO* info;
	std::uint32_t Available() const { return static_cast<std::uint32_t>(info->pchEndRead - info->pchNext); }
	void Take(std::uint8_t* to, std::uint32_t count) {
		std::memcpy(to, info->pchNext, count);
		info->pchNext += count;
	}
	bool Advance() { return mmioAdvance(file, info, MMIO_READ) == 0; }
	void Zero(std::uint8_t* to, std::uint32_t count) { std::memset(to, 0, count); }
};

// The loop's stand-in, called by the thunk: 0 when the buffer is filled, else the game's failure path is taken.
UInt32 __stdcall FillBuffer(HMMIO file, UInt8* destination, UInt32 count, MMIOINFO* info) {
	bird_probe::Timer timer(&bird_probe::Times::copy);
	LARGE_INTEGER begin, end;
	QueryPerformanceCounter(&begin);
	MmioPort port{file, info};
	wf::Counts counts;
	const wf::Result result = wf::Fill(destination, count, port, counts);
	QueryPerformanceCounter(&end);
	const unsigned long long took = static_cast<unsigned long long>(end.QuadPart - begin.QuadPart);
	AcquireSRWLockExclusive(&g_lock);
	g_counts.fills += counts.fills;
	g_counts.bytes += counts.bytes;
	g_counts.advances += counts.advances;
	g_counts.failed += counts.failed;
	g_counts.shortFiles += counts.shortFiles;
	g_counts.zeroed += counts.zeroed;
	g_ticks += took;
	g_longest = took > g_longest ? took : g_longest;
	ReleaseSRWLockExclusive(&g_lock);
	return result == wf::Result::Filled ? 0u : 1u;
}

void Rel32(UInt8* code, UInt32& at, UInt32 base, UInt32 target) {
	const UInt32 value = target - (base + at + 4);
	std::memcpy(code + at, &value, 4);
	at += 4;
}

// lea eax,[esp+0x64]; push eax; push [esp+0x34]; push ebx; push esi; call FillBuffer; test eax,eax;
// jnz the failure path; jmp behind the loop.
bool BuildThunk(UInt32* thunkAddress) {
	UInt8* code = static_cast<UInt8*>(AllocExecutable(48));
	if (code == nullptr) {
		return false;
	}
	const UInt32 base = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(code));
	UInt32 at = 0;
	const UInt8 head[] = {0x8D, 0x44, 0x24, kInfoAtEsp, 0x50, 0xFF, 0x74, 0x24, static_cast<UInt8>(kSizeAtEsp + 4), 0x53, 0x56, 0xE8};
	std::memcpy(code, head, sizeof(head));
	at = sizeof(head);
	Rel32(code, at, base, static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&FillBuffer)));
	const UInt8 test[] = {0x85, 0xC0, 0x0F, 0x85};
	std::memcpy(code + at, test, sizeof(test));
	at += sizeof(test);
	Rel32(code, at, base, kAdvanceFailed);
	code[at++] = 0xE9;
	Rel32(code, at, base, kAfterLoop);
	*thunkAddress = base;
	return true;
}

}  // namespace

void InstallWavFill(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	g_log = log;
	if (GetPrivateProfileIntA("Route", "WavFill", 0, iniPath) != 2) {
		return;
	}
	if (!Verify(kLoopHead, kLoopHeadBytes, sizeof(kLoopHeadBytes))) {
		char found[64];
		DescribeBytes(kLoopHead, found, sizeof(found));
		log("Route: wav fill - not installed: 0x%08X holds %s, not the loop's head", kLoopHead, found);
		return;
	}
	UInt32 thunk = 0;
	if (!BuildThunk(&thunk)) {
		log("Route: wav fill - not installed: no memory for the thunk");
		return;
	}
	UInt8 patch[sizeof(kLoopHeadBytes)] = {0xE9, 0, 0, 0, 0, 0x90};
	const UInt32 relative = thunk - (kLoopHead + 5);
	std::memcpy(patch + 1, &relative, 4);
	if (!SafeWrite(kLoopHead, patch, sizeof(patch))) {
		log("Route: wav fill - not installed: the write at 0x%08X failed", kLoopHead);
		return;
	}
	g_on = true;
	log("Route: wav fill - on: the WAV reader's copy at 0x%08X goes window by window (thunk at 0x%08X)", kLoopHead, thunk);
}

void LogWavFillSummary() {
	if (!g_on || g_log == nullptr) {
		return;
	}
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	AcquireSRWLockExclusive(&g_lock);
	const wf::Counts counts = g_counts;
	const unsigned long long ticks = g_ticks, longest = g_longest;
	ReleaseSRWLockExclusive(&g_lock);
	const double perMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	g_log("Route: wav fill (on) - since the start %llu buffers filled, %.1f MiB, %.3f ms in all (the longest %.3f ms), %llu windows asked for; "
	      "%llu failed advances, %llu files shorter than their chunk (%llu bytes zeroed)",
	      counts.fills, static_cast<double>(counts.bytes) / (1024.0 * 1024.0), static_cast<double>(ticks) / perMs, static_cast<double>(longest) / perMs,
	      counts.advances, counts.failed, counts.shortFiles, counts.zeroed);
}

}  // namespace obng::plugin
