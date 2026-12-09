#include "SoundAttachSpread.h"

#include <windows.h>

#include <cstdint>
#include <cstring>
#include <memory>

#include "GridMovePauseAhead.h"
#include "Memory.h"
#include "StepHooks.h"
#include "engine/sound/SoundAttachSpreadLogic.h"

namespace obng::plugin {

namespace {

namespace sas = obng::engine::sound::attach_spread;

// Read 2026-12-09 in Oblivion.exe 1.2.416 (objdump; tes4decomp TESObjectREFR.cpp:7115): TESObjectREFR::AttachSound,
// __thiscall(reference, bool attach), RET 4; the entry cmp byte ptr [esp+4],0 (five bytes; its flags are read by the
// je at 0x004D931B, after pushes and a mov). A form's id at +0x0C. TESForm::GetFormByNumericID 0x0046B250,
// __cdecl(id) -> form (xOBSE's LookupFormByID; EditorIdKeys.cpp uses it too).
constexpr UInt32 kAttachSound = 0x004D9310;
constexpr UInt8 kAttachSoundBytes[] = {0x80, 0x7C, 0x24, 0x04, 0x00};
constexpr UInt32 kFormById = 0x0046B250;
constexpr UInt32 kFormId = 0x0C;
// TES::AttachModel 0x00441EF0, for a reference whose base form is a sound (type 0x0A): `E8 2C C5 26 00` at
// 0x00441F7F - call AudioManager::SpawnSoundReference 0x006AE4B0, __thiscall(audio, NiPoint3 by value, TESSound*,
// reference id, bool, bool), RET 0x1C; EAX is not read after it (0x00441F84 loads [esi+8]). The audio manager:
// [[0x00B33398]+0x24] (0x00441F39).
constexpr UInt32 kModelSpawnCall = 0x00441F7F;
// The same function's three other spawns - for an activator (0x00441FFD), a door (0x004420AB) and a light
// (0x00442163) with a loop sound and no sound handle yet: call 0x006AE4B0 with ECX the audio manager and ESI the
// reference all through the function (0x00441EF6 mov esi,[esp+0x18]), the handle handed to ExtraDataList::SetSound
// 0x00423B10 right after, which does nothing for a null handle while the reference has no sound extra
// (tes4decomp ExtraDataList.cpp:5073). TESObjectREFR::AttachSound's branches for the three kinds make the same
// spawn with the same arguments and set the same extra (TESObjectREFR.cpp:7127 - :7180).
constexpr UInt32 kModelLoopCalls[] = {0x00441FFD, 0x004420AB, 0x00442163};
constexpr UInt32 kSpawnSoundReference = 0x006AE4B0;
constexpr UInt32 kMain = 0x00B33398, kMainAudio = 0x24;

using AttachSoundFn = void(__thiscall*)(void* reference, UInt32 attach);
using FormByIdFn = void*(__cdecl*)(UInt32 id);
using SpawnFn = void*(__thiscall*)(void* audio, float x, float y, float z, void* sound, UInt32 referenceId, UInt32 a, UInt32 b);

LogFn g_log = nullptr;
bool g_on = false;
void* g_original = nullptr;
volatile DWORD g_mainThread = 0;
std::unique_ptr<sas::Queue> g_queue;  // the main thread's alone
double g_spentMs = 0.0;                // this frame, the main thread's alone
double g_ticksPerMs = 1.0;
SRWLOCK g_lock = SRWLOCK_INIT;
sas::Counts g_counts;
UInt32 g_framesStood = 0;                // the main thread's alone
LARGE_INTEGER g_waitingSince = {};       // when the row last went from empty to waiting
bool g_waitingTimed = false;
double g_longestWaitMs = 0.0;

double Timed(void* reference) {
	LARGE_INTEGER t0, t1;
	QueryPerformanceCounter(&t0);
	reinterpret_cast<AttachSoundFn>(g_original)(reference, 1);
	QueryPerformanceCounter(&t1);
	return static_cast<double>(t1.QuadPart - t0.QuadPart) / g_ticksPerMs;
}

double TimedSpawn(void* audio, const sas::Kept& kept) {
	LARGE_INTEGER t0, t1;
	QueryPerformanceCounter(&t0);
	reinterpret_cast<SpawnFn>(static_cast<std::uintptr_t>(kSpawnSoundReference))(audio, kept.position[0], kept.position[1], kept.position[2],
	                                                                             reinterpret_cast<void*>(kept.sound), kept.formId, kept.flags[0], kept.flags[1]);
	QueryPerformanceCounter(&t1);
	return static_cast<double>(t1.QuadPart - t0.QuadPart) / g_ticksPerMs;
}

void* FormById(UInt32 id) { return reinterpret_cast<FormByIdFn>(static_cast<std::uintptr_t>(kFormById))(id); }

void Count(std::uint64_t sas::Counts::* field) {
	AcquireSRWLockExclusive(&g_lock);
	g_counts.*field += 1;
	if (g_queue->Waiting() > g_counts.longestQueue) {
		g_counts.longestQueue = g_queue->Waiting();
	}
	ReleaseSRWLockExclusive(&g_lock);
}

void __fastcall AttachSound(UInt8* reference, void* /*edx*/, UInt32 attach) {
	const AttachSoundFn original = reinterpret_cast<AttachSoundFn>(g_original);
	if (g_mainThread == 0 || GetCurrentThreadId() != g_mainThread) {
		original(reference, attach);
		return;
	}
	const std::uintptr_t handle = reinterpret_cast<std::uintptr_t>(reference);
	if ((attach & 0xFF) == 0) {
		if (g_queue->Waiting() != 0) {
			const bool attach_ = g_queue->Remove(handle);
			const bool spawn = g_queue->Remove(handle | sas::kModelSpawn);
			if (attach_ || spawn) {
				Count(&sas::Counts::detached);
			}
		}
		original(reference, attach);
		return;
	}
	switch (sas::Decide(*g_queue, handle, g_spentMs)) {
	case sas::Attach::Already:
		Count(&sas::Counts::again);
		return;
	case sas::Attach::Now:
		g_spentMs += Timed(reference);
		Count(&sas::Counts::atOnce);
		return;
	case sas::Attach::Keep:
		break;
	}
	sas::Kept kept;
	kept.reference = handle;
	std::memcpy(&kept.formId, reference + kFormId, sizeof(kept.formId));
	UInt32 vtable = 0;
	std::memcpy(&vtable, reference, sizeof(vtable));
	kept.vtable = vtable;
	if (!g_queue->Add(kept)) {
		Count(&sas::Counts::noRoom);
		original(reference, attach);
		return;
	}
	Count(&sas::Counts::kept);
}

// In place of TES::AttachModel's spawn for a sound reference: within the frame's budget and with nobody waiting
// now, else kept. The handle is not read by the caller.
void* __fastcall ModelSpawn(void* audio, void* /*edx*/, float x, float y, float z, UInt8* sound, UInt32 referenceId, UInt32 a, UInt32 b) {
	const SpawnFn original = reinterpret_cast<SpawnFn>(static_cast<std::uintptr_t>(kSpawnSoundReference));
	void* reference = g_mainThread != 0 && GetCurrentThreadId() == g_mainThread && sound != nullptr && referenceId != 0 ? FormById(referenceId) : nullptr;
	if (reference == nullptr) {
		return original(audio, x, y, z, sound, referenceId, a, b);
	}
	sas::Kept kept;
	kept.reference = reinterpret_cast<std::uintptr_t>(reference) | sas::kModelSpawn;
	kept.formId = referenceId;
	UInt32 vtable = 0;
	std::memcpy(&vtable, reference, sizeof(vtable));
	kept.vtable = vtable;
	kept.sound = reinterpret_cast<std::uintptr_t>(sound);
	std::memcpy(&kept.soundId, sound + kFormId, sizeof(kept.soundId));
	kept.position[0] = x;
	kept.position[1] = y;
	kept.position[2] = z;
	kept.flags[0] = static_cast<UInt8>(a);
	kept.flags[1] = static_cast<UInt8>(b);
	switch (sas::Decide(*g_queue, kept.reference, g_spentMs)) {
	case sas::Attach::Already:
		Count(&sas::Counts::again);
		return nullptr;
	case sas::Attach::Now:
		break;
	case sas::Attach::Keep:
		if (g_queue->Add(kept)) {
			Count(&sas::Counts::kept);
			return nullptr;
		}
		Count(&sas::Counts::noRoom);
		break;
	}
	LARGE_INTEGER t0, t1;
	QueryPerformanceCounter(&t0);
	void* handle = original(audio, x, y, z, sound, referenceId, a, b);
	QueryPerformanceCounter(&t1);
	g_spentMs += static_cast<double>(t1.QuadPart - t0.QuadPart) / g_ticksPerMs;
	Count(&sas::Counts::atOnce);
	return handle;
}

// In place of TES::AttachModel's spawn of an activator's, a door's or a light's loop sound (the reference pushed
// in front of the arguments by the thunk below): within the budget now; else an AttachSound is kept for the
// reference - it spawns the same sound and sets the same extra when its turn comes - and the caller gets no handle.
void* __fastcall ModelLoop(void* audio, void* /*edx*/, UInt8* reference, float x, float y, float z, UInt8* sound, UInt32 referenceId, UInt32 a, UInt32 b) {
	const SpawnFn original = reinterpret_cast<SpawnFn>(static_cast<std::uintptr_t>(kSpawnSoundReference));
	if (g_mainThread == 0 || GetCurrentThreadId() != g_mainThread || reference == nullptr) {
		return original(audio, x, y, z, sound, referenceId, a, b);
	}
	const std::uintptr_t handle = reinterpret_cast<std::uintptr_t>(reference);
	switch (sas::Decide(*g_queue, handle, g_spentMs)) {
	case sas::Attach::Already:
		Count(&sas::Counts::again);
		return nullptr;
	case sas::Attach::Now:
		break;
	case sas::Attach::Keep: {
		sas::Kept kept;
		kept.reference = handle;
		std::memcpy(&kept.formId, reference + kFormId, sizeof(kept.formId));
		UInt32 vtable = 0;
		std::memcpy(&vtable, reference, sizeof(vtable));
		kept.vtable = vtable;
		if (g_queue->Add(kept)) {
			Count(&sas::Counts::kept);
			return nullptr;
		}
		Count(&sas::Counts::noRoom);
		break;
	}
	}
	LARGE_INTEGER t0, t1;
	QueryPerformanceCounter(&t0);
	void* made = original(audio, x, y, z, sound, referenceId, a, b);
	QueryPerformanceCounter(&t1);
	g_spentMs += static_cast<double>(t1.QuadPart - t0.QuadPart) / g_ticksPerMs;
	Count(&sas::Counts::atOnce);
	return made;
}

// Entered in place of the call: ESI, the reference, goes in front of the arguments (ModelLoop takes it off again).
__declspec(naked) void ModelLoopThunk() {
	__asm {
		pop eax
		push esi
		push eax
		jmp ModelLoop
	}
}

// Each frame on the main thread: the kept attaches under the frame's budget, the oldest first.
void Step() {
	if (g_mainThread == 0) {
		g_mainThread = GetCurrentThreadId();
	}
	// A grid's move this frame or in the next few: nothing of the frame's millisecond is spent before it, and the
	// move's own attaches are all kept.
	const bool moveNear = GridMoveIsNear() && g_framesStood < sas::kMostFramesWaitingForMove;
	if (g_queue->Waiting() != 0 && !g_waitingTimed) {
		QueryPerformanceCounter(&g_waitingSince);
		g_waitingTimed = true;
	}
	if (moveNear) {
		g_spentMs = sas::kBudgetMs;
		if (g_queue->Waiting() != 0) {
			++g_framesStood;
			Count(&sas::Counts::framesStoodForMove);
		}
		return;
	}
	g_framesStood = 0;
	g_spentMs = 0.0;
	sas::Kept kept;
	while (g_spentMs < sas::kBudgetMs && g_queue->Next(kept)) {
		const bool modelSpawn = (kept.reference & sas::kModelSpawn) != 0;
		UInt8* reference = reinterpret_cast<UInt8*>(kept.reference & ~sas::kModelSpawn);
		UInt32 vtable = 0;
		bool there = FormById(kept.formId) == reference && (std::memcpy(&vtable, reference, sizeof(vtable)), vtable == kept.vtable);
		void* audio = nullptr;
		if (there && modelSpawn) {  // the base sound still the same form, the audio manager there
			const UInt32 main = *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(kMain));
			audio = main != 0 ? *reinterpret_cast<void* const*>(static_cast<std::uintptr_t>(main + kMainAudio)) : nullptr;
			there = audio != nullptr && FormById(kept.soundId) == reinterpret_cast<void*>(kept.sound);
		}
		if (!there) {
			Count(&sas::Counts::gone);
			continue;
		}
		g_spentMs += modelSpawn ? TimedSpawn(audio, kept) : Timed(reference);
		Count(&sas::Counts::later);
	}
	if (g_waitingTimed && g_queue->Waiting() == 0) {
		LARGE_INTEGER now;
		QueryPerformanceCounter(&now);
		const double ms = static_cast<double>(now.QuadPart - g_waitingSince.QuadPart) / g_ticksPerMs;
		g_longestWaitMs = ms > g_longestWaitMs ? ms : g_longestWaitMs;
		g_waitingTimed = false;
	}
}

}  // namespace

void InstallSoundAttachSpread(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	g_log = log;
	if (GetPrivateProfileIntA("Route", "SoundAttachSpread", 0, iniPath) != 2) {
		return;
	}
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	g_queue = std::make_unique<sas::Queue>();
	if (!AddStepHook(&Step, "the kept sound attaches", log)) {
		log("Route: sound attach spread - not installed: no step hook");
		return;
	}
	g_on = InstallEntryDetour("TESObjectREFR::AttachSound 0x004D9310 (sound attach spread)", kAttachSound, kAttachSoundBytes, sizeof(kAttachSoundBytes),
	                          reinterpret_cast<const void*>(&AttachSound), &g_original, log, DetourRole::Route);
	if (!g_on) {
		return;
	}
	// The second place: the sound reference's spawn in TES::AttachModel (only with the first: a detach takes both out).
	UInt8 call[5] = {0xE8}, mine[5] = {0xE8};
	const UInt32 toOriginal = kSpawnSoundReference - (kModelSpawnCall + 5);
	const UInt32 toMine = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&ModelSpawn)) - (kModelSpawnCall + 5);
	std::memcpy(call + 1, &toOriginal, 4);
	std::memcpy(mine + 1, &toMine, 4);
	if (std::memcmp(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(kModelSpawnCall)), call, sizeof(call)) != 0
	    || !SafeWrite(kModelSpawnCall, mine, sizeof(mine))) {
		log("Route: sound attach spread - the sound reference's spawn at %08X is not the game's own or could not be written; that one stays in the move's frame",
		    kModelSpawnCall);
	}
	for (const UInt32 site : kModelLoopCalls) {
		const UInt32 siteOriginal = kSpawnSoundReference - (site + 5);
		const UInt32 siteMine = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&ModelLoopThunk)) - (site + 5);
		std::memcpy(call + 1, &siteOriginal, 4);
		std::memcpy(mine + 1, &siteMine, 4);
		if (std::memcmp(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(site)), call, sizeof(call)) != 0 || !SafeWrite(site, mine, sizeof(mine))) {
			log("Route: sound attach spread - the loop sound's spawn at %08X is not the game's own or could not be written; that one stays in the move's frame", site);
		}
	}
}

void LogSoundAttachSpreadSummary() {
	if (!g_on || g_log == nullptr) {
		return;
	}
	AcquireSRWLockExclusive(&g_lock);
	const sas::Counts c = g_counts;
	ReleaseSRWLockExclusive(&g_lock);
	g_log("Route: sound attach spread (on) - since the start %llu attaches run at once, %llu kept for later frames (%llu run then, %llu detached before "
	      "their turn, %llu gone by then), %llu asked again while kept, %llu the game's way for want of room; the most waiting at once %llu; the "
	      "longest time from the first kept one to an empty row %.0f ms; %llu frames stood still for a grid's move",
	      c.atOnce, c.kept, c.later, c.detached, c.gone, c.again, c.noRoom, c.longestQueue, g_longestWaitMs, c.framesStoodForMove);
}

}  // namespace obng::plugin
