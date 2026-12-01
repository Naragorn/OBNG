#include "DeviceCallCensus.h"

#include <windows.h>

#include <d3d9.h>

#include <cstring>

#include "DeviceCallCensusLogic.h"
#include "Memory.h"

namespace obng::plugin {

namespace {

namespace dc = obng::plugin::device_call_census;

// IDirect3D*9's slots (d3d9.h's method order): a buffer's Lock 11 / Unlock 12; a texture's and a cube texture's
// LockRect 19 / UnlockRect 20; a surface's LockRect 13 / UnlockRect 14 / GetDC 15; a query's Issue 6 / GetData 7.
struct ResourceSlot {
	std::uint32_t id;
	std::uint32_t slot;
	std::uint32_t flagsAt;  // the flags' place on the caller's stack, in dwords from the return address (0: none)
};
constexpr ResourceSlot kBufferSlots[] = {{dc::kVertexBufferLock, 11, 5}, {dc::kVertexBufferUnlock, 12, 0}};
constexpr ResourceSlot kIndexSlots[] = {{dc::kIndexBufferLock, 11, 5}, {dc::kIndexBufferUnlock, 12, 0}};
constexpr ResourceSlot kTextureSlots[] = {{dc::kTextureLockRect, 19, 5}, {dc::kTextureUnlockRect, 20, 0}};
constexpr ResourceSlot kCubeSlots[] = {{dc::kCubeTextureLockRect, 19, 6}, {dc::kCubeTextureUnlockRect, 20, 0}};
constexpr ResourceSlot kSurfaceSlots[] = {{dc::kSurfaceLockRect, 13, 4}, {dc::kSurfaceUnlockRect, 14, 0}, {dc::kSurfaceGetDC, 15, 0}};
constexpr ResourceSlot kQuerySlots[] = {{dc::kQueryIssue, 6, 0}, {dc::kQueryGetData, 7, 4}};

constexpr std::uint32_t kThunkBytes = 32;

struct Range {
	std::uintptr_t begin = 0, end = 0;
	bool Holds(std::uintptr_t a) const { return a >= begin && a < end; }
};

dc::Census* g_census = nullptr;
LogFn g_log = nullptr;
bool g_attached = false;
DWORD g_renderThread = 0;
Range g_exe, g_obng, g_obvr;
void* g_original[dc::kCalls] = {};
std::uint32_t g_flagsAt[dc::kCalls] = {};
UInt8* g_thunks = nullptr;

Range ModuleRange(HMODULE module) {
	Range r;
	if (module == nullptr) {
		return r;
	}
	const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
	const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const UInt8*>(module) + dos->e_lfanew);
	r.begin = reinterpret_cast<std::uintptr_t>(module);
	r.end = r.begin + nt->OptionalHeader.SizeOfImage;
	return r;
}

dc::Caller CallerOf(std::uintptr_t returnAddress) {
	return g_exe.Holds(returnAddress) ? dc::kExe : g_obng.Holds(returnAddress) ? dc::kObng : g_obvr.Holds(returnAddress) ? dc::kObvr : dc::kOther;
}

// Every wrapped slot's thunk calls this with the call's id and the caller's stack (its return address first).
void __stdcall Note(std::uint32_t id, const std::uint32_t* stack) {
	const std::uint32_t at = g_flagsAt[id];
	g_census->Note(id, CallerOf(stack[0]), GetCurrentThreadId() == g_renderThread, at != 0 ? stack[at] : 0);
}

// push esp; push id; call Note; jmp [g_original + id] - the caller's registers but EAX, ECX and EDX and its stack
// untouched (a COM call passes everything on the stack; the three are the callee's to clobber).
void* MakeThunk(std::uint32_t id) {
	UInt8* t = g_thunks + id * kThunkBytes;
	const auto note = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&Note));
	const auto original = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(&g_original[id]));
	t[0] = 0x54;
	t[1] = 0x68;
	std::memcpy(t + 2, &id, 4);
	t[6] = 0xE8;
	const std::uint32_t rel = note - static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(t + 11));
	std::memcpy(t + 7, &rel, 4);
	t[11] = 0xFF;
	t[12] = 0x25;
	std::memcpy(t + 13, &original, 4);
	return t;
}

bool Wrap(void** vtable, std::uint32_t slot, std::uint32_t id, std::uint32_t flagsAt) {
	g_original[id] = vtable[slot];
	g_flagsAt[id] = flagsAt;
	void* thunk = MakeThunk(id);
	return SafeWrite(static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&vtable[slot])), &thunk, sizeof(thunk));
}

template <std::size_t N>
std::uint32_t WrapResource(IUnknown* object, const ResourceSlot (&slots)[N]) {
	if (object == nullptr) {
		return 0;
	}
	void** vtable = *reinterpret_cast<void***>(object);
	std::uint32_t wrapped = 0;
	for (const ResourceSlot& s : slots) {
		wrapped += Wrap(vtable, s.slot, s.id, s.flagsAt) ? 1u : 0u;
	}
	object->Release();
	return wrapped;
}

// One of each resource made through the device's own (still unwrapped) methods, for their classes' vtables.
std::uint32_t WrapResources(IDirect3DDevice9* d) {
	IDirect3DVertexBuffer9* vb = nullptr;
	IDirect3DIndexBuffer9* ib = nullptr;
	IDirect3DTexture9* tex = nullptr;
	IDirect3DCubeTexture9* cube = nullptr;
	IDirect3DQuery9* query = nullptr;
	d->CreateVertexBuffer(64, D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, &vb, nullptr);
	d->CreateIndexBuffer(64, D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_DEFAULT, &ib, nullptr);
	d->CreateTexture(4, 4, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tex, nullptr);
	d->CreateCubeTexture(4, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &cube, nullptr);
	d->CreateQuery(D3DQUERYTYPE_EVENT, &query);
	IDirect3DSurface9* surface = nullptr;
	if (tex != nullptr) {
		tex->GetSurfaceLevel(0, &surface);
	}
	return WrapResource(vb, kBufferSlots) + WrapResource(ib, kIndexSlots) + WrapResource(surface, kSurfaceSlots) + WrapResource(tex, kTextureSlots) +
	       WrapResource(cube, kCubeSlots) + WrapResource(query, kQuerySlots);
}

}  // namespace

void InstallDeviceCallCensus(const char* iniPath, LogFn log) {
	if (iniPath == nullptr || GetPrivateProfileIntA("Probe", "DeviceCallCensus", 0, iniPath) == 0 || g_census != nullptr) {
		return;
	}
	g_thunks = static_cast<UInt8*>(AllocExecutable(dc::kCalls * kThunkBytes));
	if (g_thunks == nullptr) {
		log("Probe: device calls - no executable memory, off");
		return;
	}
	g_census = new dc::Census;
	g_log = log;
	log("Probe: device calls on - every device call and resource lock counted by what a device thread would do with it (a measurement)");
}

void DeviceCallCensusAttach(void* device) {
	if (g_census == nullptr || g_attached || device == nullptr) {
		return;
	}
	g_attached = true;
	g_renderThread = GetCurrentThreadId();
	g_exe = ModuleRange(GetModuleHandleA(nullptr));
	g_obvr = ModuleRange(GetModuleHandleA("OBVR.dll"));
	HMODULE self = nullptr;
	GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(&Note), &self);
	g_obng = ModuleRange(self);
	auto* const d = static_cast<IDirect3DDevice9*>(device);
	const std::uint32_t resources = WrapResources(d);
	void** vtable = *reinterpret_cast<void***>(device);
	std::uint32_t wrapped = 0;
	for (std::uint32_t slot = 0; slot < dc::kDeviceSlots; ++slot) {
		wrapped += Wrap(vtable, slot, slot, 0) ? 1u : 0u;
	}
	g_log("Probe: device calls - %u of %u device slots and %u resource slots wrapped (device %p, render thread %lu; OBVR %s)", wrapped, dc::kDeviceSlots,
	      resources, device, static_cast<unsigned long>(g_renderThread), g_obvr.begin != 0 ? "found" : "not found");
}

void LogDeviceCallCensusSummary() {
	if (g_census == nullptr || g_log == nullptr || !g_attached) {
		return;
	}
	char line[3000];
	g_census->Format(line, sizeof(line), 16);  // read on the summary's thread while the render thread counts: a frame apart at worst
	g_census->Clear();
	g_log("%s", line);
}

}  // namespace obng::plugin
