#include "SoundBufferShare.h"

#include <windows.h>

#include <mmsystem.h>

#include <dsound.h>

#include <cstddef>
#include <cstring>
#include <string>
#include <vector>

#include "engine/sound/SoundBufferShareLogic.h"

namespace obng::plugin {

namespace {

namespace share = obng::engine::sound::buffer_share;

// Read 2026-12-09 in Oblivion.exe 1.2.416 (objdump; tes4decomp AudioManager.cpp:443):
// AudioManager::FillBufferFromWavFile, __thiscall(manager, IDirectSoundBuffer** out, char* name, UInt32 type,
// DSBUFFERDESC* descOut) -> the sound's length in ms as UInt16 (0: failed), RET 0x10.
//   0x006AABD0 sub esp,0x210                  the entry, six bytes
//   0x006AABEE cmp dword ptr [ebp+8],0        the manager's IDirectSound at +0x08
//   0x006AAE31 test byte ptr [ebp+0xAC],4     the manager's flags: bit 4 adds DSBCAPS_GLOBALFOCUS... to the buffer's
//   0x006AAE89 call 0x00401F00 with 0x12      the format's copy for descOut, the game's allocator
// The caller (CreateTESGameSound 0x006AC610) reads descOut->dwBufferBytes and frees descOut->lpwfxFormat.
constexpr UInt32 kReader = 0x006AABD0;
constexpr UInt8 kReaderBytes[] = {0x81, 0xEC, 0x10, 0x02, 0x00, 0x00};
constexpr UInt32 kDirectSoundAt = 0x08;
constexpr UInt32 kFlagsAt = 0xAC;
constexpr UInt32 kGameNew = 0x00401F00;  // __cdecl(size)
constexpr UInt32 kFormatBytes = 0x12;
static_assert(sizeof(share::Format) == kFormatBytes && sizeof(WAVEFORMATEX) == kFormatBytes, "the format as the reader copies it");

using ReaderFn = UInt16(__thiscall*)(void* manager, IDirectSoundBuffer** out, char* name, UInt32 type, DSBUFFERDESC* descOut);
using NewFn = void*(__cdecl*)(UInt32 size);

LogFn g_log = nullptr;
bool g_on = false;
void* g_original = nullptr;
SRWLOCK g_lock = SRWLOCK_INIT;  // the cache and the counts: sounds are made on the main thread, voices' fallbacks on others
share::Cache g_cache;
share::Counts g_counts;
unsigned long long g_sharedTicks = 0, g_madeTicks = 0;

unsigned long long Now() {
	LARGE_INTEGER t;
	QueryPerformanceCounter(&t);
	return static_cast<unsigned long long>(t.QuadPart);
}

void Release(std::uintptr_t buffer) {
	if (buffer != 0) {
		reinterpret_cast<IDirectSoundBuffer*>(buffer)->Release();
	}
}

// A duplicate of the key's master, with the reader's answers; false when there is no master or DirectSound refuses.
bool Shared(IDirectSound* sound, const std::string& key, IDirectSoundBuffer** out, DSBUFFERDESC* descOut, UInt16* duration) {
	AcquireSRWLockExclusive(&g_lock);
	const share::Master* found = g_cache.Find(key);
	share::Master master;
	if (found != nullptr) {
		master = *found;
		reinterpret_cast<IDirectSoundBuffer*>(master.buffer)->AddRef();  // ours while the lock is let go of
	}
	ReleaseSRWLockExclusive(&g_lock);
	if (found == nullptr) {
		return false;
	}
	IDirectSoundBuffer* original = reinterpret_cast<IDirectSoundBuffer*>(master.buffer);
	IDirectSoundBuffer* duplicate = nullptr;
	const HRESULT result = sound->DuplicateSoundBuffer(original, &duplicate);
	original->Release();
	if (FAILED(result) || duplicate == nullptr) {
		AcquireSRWLockExclusive(&g_lock);
		++g_counts.duplicateFailed;
		const std::uintptr_t forgotten = g_cache.Forget(key);
		ReleaseSRWLockExclusive(&g_lock);
		Release(forgotten);
		return false;
	}
	if (descOut != nullptr) {  // as the reader fills it
		std::memset(descOut, 0, sizeof(*descOut));
		descOut->dwSize = sizeof(DSBUFFERDESC);
		descOut->dwFlags = master.flags;
		descOut->dwBufferBytes = master.bytes;
		descOut->lpwfxFormat = static_cast<WAVEFORMATEX*>(reinterpret_cast<NewFn>(static_cast<std::uintptr_t>(kGameNew))(kFormatBytes));
		if (descOut->lpwfxFormat != nullptr) {
			std::memcpy(descOut->lpwfxFormat, master.format.bytes, kFormatBytes);
		}
	}
	*out = duplicate;
	*duration = master.duration;
	return true;
}

// The game's buffer, just made and filled, kept as the key's master through a duplicate of our own.
void Keep(IDirectSound* sound, const std::string& key, IDirectSoundBuffer* made, const DSBUFFERDESC& desc, UInt16 duration) {
	if (!share::Cache::Fits(desc.dwBufferBytes) || desc.lpwfxFormat == nullptr) {
		AcquireSRWLockExclusive(&g_lock);
		++g_counts.tooLarge;
		ReleaseSRWLockExclusive(&g_lock);
		return;
	}
	IDirectSoundBuffer* ours = nullptr;
	if (FAILED(sound->DuplicateSoundBuffer(made, &ours)) || ours == nullptr) {
		AcquireSRWLockExclusive(&g_lock);
		++g_counts.duplicateFailed;
		ReleaseSRWLockExclusive(&g_lock);
		return;
	}
	share::Master master;
	master.buffer = reinterpret_cast<std::uintptr_t>(ours);
	master.flags = desc.dwFlags;
	master.bytes = desc.dwBufferBytes;
	master.duration = duration;
	std::memcpy(master.format.bytes, desc.lpwfxFormat, kFormatBytes);
	std::vector<std::uintptr_t> release;
	AcquireSRWLockExclusive(&g_lock);
	const bool again = g_cache.Find(key) != nullptr;  // a master of this key was forgotten or is kept anew: not a drop
	g_cache.Keep(key, master, release);
	++g_counts.kept;
	g_counts.dropped += release.size() - (again && !release.empty() ? 1 : 0);
	ReleaseSRWLockExclusive(&g_lock);
	for (const std::uintptr_t buffer : release) {
		Release(buffer);
	}
}

UInt16 __fastcall Reader(void* manager, void* /*edx*/, IDirectSoundBuffer** out, char* name, UInt32 type, DSBUFFERDESC* descOut) {
	const ReaderFn original = reinterpret_cast<ReaderFn>(g_original);
	IDirectSound* sound = *reinterpret_cast<IDirectSound**>(static_cast<UInt8*>(manager) + kDirectSoundAt);
	if (sound == nullptr || out == nullptr || name == nullptr || descOut == nullptr) {
		return original(manager, out, name, type, descOut);
	}
	const bool focus = (*(static_cast<const UInt8*>(manager) + kFlagsAt) & 4) != 0;
	const std::string key = share::Key(name, type, focus);
	const unsigned long long begin = Now();
	UInt16 duration = 0;
	if (Shared(sound, key, out, descOut, &duration)) {
		const unsigned long long took = Now() - begin;
		AcquireSRWLockExclusive(&g_lock);
		++g_counts.asked;
		++g_counts.shared;
		g_counts.sharedBytes += descOut->dwBufferBytes;
		g_sharedTicks += took;
		ReleaseSRWLockExclusive(&g_lock);
		return duration;
	}
	duration = original(manager, out, name, type, descOut);
	if (duration != 0 && *out != nullptr) {
		Keep(sound, key, *out, *descOut, duration);
	}
	const unsigned long long took = Now() - begin;
	AcquireSRWLockExclusive(&g_lock);
	++g_counts.asked;
	++g_counts.made;
	g_madeTicks += took;
	ReleaseSRWLockExclusive(&g_lock);
	return duration;
}

}  // namespace

void InstallSoundBufferShare(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	g_log = log;
	if (GetPrivateProfileIntA("Route", "SoundBufferShare", 0, iniPath) != 2) {
		return;
	}
	g_on = InstallEntryDetour("the WAV reader 0x006AABD0 (sound buffer share)", kReader, kReaderBytes, sizeof(kReaderBytes),
	                          reinterpret_cast<const void*>(&Reader), &g_original, log, DetourRole::Route);
}

void LogSoundBufferShareSummary() {
	if (!g_on || g_log == nullptr) {
		return;
	}
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	const double perMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	AcquireSRWLockExclusive(&g_lock);
	const share::Counts counts = g_counts;
	const std::size_t masters = g_cache.Size();
	const unsigned long long bytes = g_cache.Bytes(), shared = g_sharedTicks, made = g_madeTicks;
	ReleaseSRWLockExclusive(&g_lock);
	g_log("Route: sound buffer share (on) - since the start %llu WAV sounds: %llu as duplicates (%.1f MiB not copied, %.3f ms in all), %llu made by the "
	      "game (%.3f ms in all); %zu masters kept, %.1f MiB; %llu kept in all, %llu dropped for the budget, %llu too large or without a format, "
	      "%llu duplicates refused",
	      counts.asked, counts.shared, static_cast<double>(counts.sharedBytes) / (1024.0 * 1024.0), static_cast<double>(shared) / perMs, counts.made,
	      static_cast<double>(made) / perMs, masters, static_cast<double>(bytes) / (1024.0 * 1024.0), counts.kept, counts.dropped, counts.tooLarge,
	      counts.duplicateFailed);
}

}  // namespace obng::plugin
