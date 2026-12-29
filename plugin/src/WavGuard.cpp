#include "WavGuard.h"

#include <windows.h>
#include <mmsystem.h>
#include <dsound.h>
#include <atomic>
#include "Memory.h"
#include "WavGuardBridge.h"

namespace obng::plugin {
namespace {
namespace w = wav_bridge;
namespace guard = engine::sound::wav_guard;
using Handle = w::Handle;

LogFn g_log = nullptr;
bool g_observe = false;
std::atomic<Handle> g_pass{}, g_unsupported{}, g_short{}, g_width{}, g_rate{}, g_discarded{}, g_changed{};

void Count(guard::Decision reason) {
	using enum guard::Decision;
	auto* counter = &g_pass;
	switch (reason) {
		case Pass:        break;
		case Unsupported: counter = &g_unsupported; break;
		case Incomplete:  counter = &g_short; break;
		case ZeroWidth:   counter = &g_width; break;
		case ZeroRate:    counter = &g_rate; break;
	}
	counter->fetch_add(1, std::memory_order_relaxed);
}

template <bool Observe>
std::int32_t __stdcall ReadPcm(Handle file, Handle dest, std::int32_t requested) {
	// Resolve through the existing import, including any installed MMIO hook.
	const auto read = *static_cast<const w::Read*>(w::Pointer(w::kReadSlot));
	const auto actual = read(file, dest, requested);
	if (dest && requested == sizeof(guard::Pcm)) {
		const auto result = w::InspectRead(actual, dest);
		if constexpr (Observe) Count(result);
	}
	return actual;
}

struct DirectSound {
	static Handle Load(Handle slot) {
		Handle buffer;
		std::memcpy(&buffer, w::Pointer(slot), sizeof(buffer));
		return buffer;
	}
	static void Clear(Handle slot) { std::memset(w::Pointer(slot), 0, sizeof(Handle)); }
	static void Release(Handle value) { static_cast<IDirectSoundBuffer*>(w::Pointer(value))->Release(); }
};

void __fastcall Discard(Handle slot, Handle buffer) {
	DirectSound port;
	const bool dropped = guard::Discard(port, slot, buffer);
	(dropped ? g_discarded : g_changed).fetch_add(1, std::memory_order_relaxed);
}

UInt8* MakeStubs() {
	constexpr auto size = w::kStub * 2;
	auto* bytes = static_cast<UInt8*>(VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
	if (!bytes) return nullptr;
	const auto base = reinterpret_cast<Handle>(bytes);
	const auto target = reinterpret_cast<Handle>(&Discard);
	DWORD prior;
	if (w::Emit(bytes, w::kStub, base, target, w::kFree) &&
	    w::Emit(bytes + w::kStub, w::kStub, base + w::kStub, target, w::kClose) &&
	    VirtualProtect(bytes, size, PAGE_EXECUTE_READ, &prior) &&
	    FlushInstructionCache(GetCurrentProcess(), bytes, size)) return bytes;
	VirtualFree(bytes, 0, MEM_RELEASE);
	return nullptr;
}
}  // namespace

void InstallWavGuard(const char* iniPath, LogFn log) {
	if (g_log) return;
	const auto mode = GetPrivateProfileIntA("Route", "WavGuard", 0, iniPath);
	if (!mode) return;
	if (mode > 2 || !w::OriginalBody()) {
		log("WavGuard: invalid mode or WAV reader body changed at 0x006AABD0, off");
		return;
	}
	UInt8* stubs = MakeStubs();
	if (!stubs) {
		log("WavGuard: failed to build failure handlers, off");
		return;
	}
	const w::Read reader = mode == 1 ? &ReadPcm<true> : &ReadPcm<false>;
	const w::Plan plan(reinterpret_cast<Handle>(reader), reinterpret_cast<Handle>(stubs));
	using Result = w::Plan::Result;
	const auto status = plan.Apply(&SafeWrite);
	if (status != Result::Installed) {
		if (status == Result::RollbackFailed) {
			log("WavGuard: rollback failed, some independent guards remain active");
		} else {
			VirtualFree(stubs, 0, MEM_RELEASE);
			log("WavGuard: install refused or failed, off");
		}
		return;
	}
	g_observe = mode == 1;
	g_log = log;
	log("WavGuard: guarding PCM duration and WAV failure cleanup in 0x006AABD0, header counts %s", mode == 1 ? "on" : "off");
}

void LogWavGuardSummary() {
	if (!g_log || (!g_observe && !g_discarded.load() && !g_changed.load())) return;
	g_log("WavGuard: passed %u unsupported %u incomplete %u zero width %u zero rate %u discarded %u changed slots %u",
	      g_pass.load(), g_unsupported.load(), g_short.load(), g_width.load(), g_rate.load(), g_discarded.load(), g_changed.load());
}

}  // namespace obng::plugin
