// [Route] TextureUploadAhead: see TextureUploadAheadLogic.h.
#include "TextureUploadAhead.h"

#include <windows.h>

#include <d3d9.h>

#include <cstdlib>

#include "Memory.h"
#include "StepHooks.h"
#include "TextureUploadAheadLogic.h"

namespace obng::plugin {

namespace {

namespace tu = obng::plugin::texture_upload_ahead;

constexpr UInt32 kRendererGlobal = 0x00B3F928;  // NiDX9Renderer (xOBSE, OBVR GameAddresses.h)
constexpr UInt32 kRendererDevice = 0x280;       // its IDirect3DDevice9 (RouteStereoDraw.cpp)
// The renderer's lock: a CRITICAL_SECTION at +0x180 with its owner's thread id at +0x78 and its depth at +0x7C of
// it, kept by every enter and leave (read 2026-12-03: 0x00763565 - 0x0076357C, 0x00763596 - 0x007635A4).
constexpr UInt32 kRendererLock = 0x180;
constexpr UInt32 kLockOwner = 0x78;
constexpr UInt32 kLockDepth = 0x7C;
constexpr UInt32 kSlotCreateTexture = 23;      // d3d9.h's method order
constexpr UInt32 kSlotCreateCubeTexture = 25;

using CreateTextureFn = HRESULT(__stdcall*)(IDirect3DDevice9*, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DTexture9**, HANDLE*);
using CreateCubeFn = HRESULT(__stdcall*)(IDirect3DDevice9*, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DCubeTexture9**, HANDLE*);

tu::Mode g_mode = tu::Mode::kOff;
tu::Budget g_budget;
double g_budgetMs = 1.5;
tu::Queue g_queue;
tu::Counts g_counts;
LogFn g_log = nullptr;
CreateTextureFn g_createTexture = nullptr;
CreateCubeFn g_createCube = nullptr;
void* g_hookedDevice = nullptr;
bool g_hookFailed = false;
UInt32 g_step = 0;  // written by the main thread, read by a creator under the renderer's lock
LARGE_INTEGER g_frequency{};

UInt32 Dword(UInt32 a) { return *reinterpret_cast<volatile const UInt32*>(static_cast<std::uintptr_t>(a)); }

UInt32 RendererLock() {
	const UInt32 renderer = Dword(kRendererGlobal);
	return renderer != 0 ? renderer + kRendererLock : 0;
}

// The creator's part: the texture noted when the engine's guarded path made it.
void Note(IUnknown* texture, UINT width, UINT height, UINT levels, D3DFORMAT format, D3DPOOL pool, bool cube) {
	++g_counts.created;
	const UInt32 lock = RendererLock();
	if (lock == 0 || !tu::Noted(static_cast<std::uint32_t>(pool), Dword(lock + kLockOwner), GetCurrentThreadId())) {
		return;
	}
	const std::uint64_t bytes = tu::EstimatedBytes(width, height, levels, static_cast<std::uint32_t>(format), cube);
	++g_counts.noted;
	g_counts.notedBytes += bytes;
	if (g_mode != tu::Mode::kOn) {
		return;
	}
	texture->AddRef();  // held until its pre-load: the engine may let it go before
	if (!g_queue.Push(tu::Entry{static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(texture)), g_step, bytes})) {
		texture->Release();
		++g_counts.dropped;
	}
}

HRESULT __stdcall HookedCreateTexture(IDirect3DDevice9* device, UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                                      IDirect3DTexture9** texture, HANDLE* shared) {
	const HRESULT result = g_createTexture(device, width, height, levels, usage, format, pool, texture, shared);
	if (SUCCEEDED(result) && texture != nullptr && *texture != nullptr) {
		Note(*texture, width, height, levels, format, pool, false);
	}
	return result;
}

HRESULT __stdcall HookedCreateCube(IDirect3DDevice9* device, UINT edge, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                                   IDirect3DCubeTexture9** texture, HANDLE* shared) {
	const HRESULT result = g_createCube(device, edge, levels, usage, format, pool, texture, shared);
	if (SUCCEEDED(result) && texture != nullptr && *texture != nullptr) {
		Note(*texture, edge, edge, levels, format, pool, true);
	}
	return result;
}

template <class Fn>
bool HookSlot(void** table, UInt32 slot, Fn hook, Fn* original) {
	*original = reinterpret_cast<Fn>(table[slot]);
	void* value = reinterpret_cast<void*>(hook);
	return SafeWrite(static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&table[slot])), &value, sizeof(value));
}

void EnsureHooks() {
	if (g_hookedDevice != nullptr || g_hookFailed) {
		return;
	}
	const UInt32 renderer = Dword(kRendererGlobal);
	const UInt32 device = renderer != 0 ? Dword(renderer + kRendererDevice) : 0;
	if (device == 0) {
		return;
	}
	void** table = *reinterpret_cast<void***>(static_cast<std::uintptr_t>(device));
	const bool hooked = HookSlot(table, kSlotCreateTexture, &HookedCreateTexture, &g_createTexture) &&
	                    HookSlot(table, kSlotCreateCubeTexture, &HookedCreateCube, &g_createCube);
	g_hookFailed = !hooked;
	g_hookedDevice = hooked ? reinterpret_cast<void*>(static_cast<std::uintptr_t>(device)) : nullptr;
	g_log(hooked ? "Route: texture upload ahead - the device's CreateTexture and CreateCubeTexture hooked in its method table at %p"
	             : "Route: texture upload ahead - the device's method table at %p could not be written; off",
	      static_cast<void*>(table));
}

// The step's part, on the main thread: the noted textures pre-loaded within the budget, under the renderer's lock
// (no creator is inside its create then, and none starts one before the leave).
void PreloadSome() {
	const UInt32 lock = RendererLock();
	if (lock == 0 || g_queue.Size() == 0) {
		return;
	}
	auto* const section = reinterpret_cast<CRITICAL_SECTION*>(static_cast<std::uintptr_t>(lock));
	if (TryEnterCriticalSection(section) == 0) {
		++g_counts.lockBusy;
		return;
	}
	// The owner and depth as the engine's own enter keeps them.
	auto* const depth = reinterpret_cast<UInt32*>(static_cast<std::uintptr_t>(lock + kLockDepth));
	auto* const owner = reinterpret_cast<UInt32*>(static_cast<std::uintptr_t>(lock + kLockOwner));
	*depth += 1;
	*owner = GetCurrentThreadId();
	LARGE_INTEGER start{};
	QueryPerformanceCounter(&start);
	const LONGLONG budgetTicks = static_cast<LONGLONG>(g_budgetMs * static_cast<double>(g_frequency.QuadPart) / 1000.0);
	std::uint64_t bytes = 0;
	std::uint32_t taken = 0;
	LARGE_INTEGER now = start;
	while (g_queue.Size() != 0 && tu::TakeNow(g_queue.Front(), g_step, g_budget, bytes, taken, now.QuadPart - start.QuadPart >= budgetTicks)) {
		const tu::Entry entry = g_queue.Front();
		g_queue.Pop();
		auto* const texture = reinterpret_cast<IDirect3DBaseTexture9*>(static_cast<std::uintptr_t>(entry.texture));
		texture->PreLoad();
		texture->Release();
		bytes += entry.bytes;
		++taken;
		QueryPerformanceCounter(&now);
	}
	*depth -= 1;
	if (*depth == 0) {
		*owner = 0;
	}
	LeaveCriticalSection(section);
	if (taken != 0) {
		const std::uint64_t ticks = static_cast<std::uint64_t>(now.QuadPart - start.QuadPart);
		g_counts.preloaded += taken;
		g_counts.preloadedBytes += bytes;
		g_counts.ticks += ticks;
		g_counts.longestTicks = ticks > g_counts.longestTicks ? ticks : g_counts.longestTicks;
		++g_counts.stepsWithWork;
	}
}

void BeforeStep() {
	++g_step;
	++g_counts.steps;
	EnsureHooks();
	if (g_mode == tu::Mode::kOn) {
		PreloadSome();
	}
}

}  // namespace

void InstallTextureUploadAhead(const char* iniPath, LogFn log) {
	g_mode = tu::ModeOf(static_cast<int>(GetPrivateProfileIntA("Route", "TextureUploadAhead", 0, iniPath)));
	if (g_mode == tu::Mode::kOff) {
		return;
	}
	g_log = log;
	QueryPerformanceFrequency(&g_frequency);
	g_budget.bytes = static_cast<std::uint64_t>(GetPrivateProfileIntA("Route", "TextureUploadAheadKB", 4096, iniPath)) * 1024u;
	g_budget.minAgeSteps = GetPrivateProfileIntA("Route", "TextureUploadAheadAgeSteps", 2, iniPath);
	char text[32] = "";
	GetPrivateProfileStringA("Route", "TextureUploadAheadMs", "1.5", text, sizeof(text), iniPath);
	const double ms = std::strtod(text, nullptr);
	g_budgetMs = ms > 0.0 ? ms : 1.5;
	if (!AddStepHook(&BeforeStep, "the texture uploads ahead of the first draw", log)) {
		g_mode = tu::Mode::kOff;
		return;
	}
	log("Route: texture upload ahead (%s) - managed textures created under the renderer's lock are pre-loaded at a step's start: %u KB and %.1f ms "
	    "a step at most, from %u steps after their creation",
	    g_mode == tu::Mode::kOn ? "on" : "counting only", static_cast<unsigned>(g_budget.bytes / 1024u), g_budgetMs, g_budget.minAgeSteps);
}

void LogTextureUploadAheadSummary() {
	if (g_mode == tu::Mode::kOff || g_log == nullptr) {
		return;
	}
	char line[700];
	// Read while the main thread and the loader count: a texture apart at worst.
	tu::FormatSummary(g_counts, g_mode, g_queue.Size(), static_cast<double>(g_frequency.QuadPart) / 1000.0, line, sizeof(line));
	g_counts = tu::Counts{};
	g_log("%s", line);
}

}  // namespace obng::plugin
