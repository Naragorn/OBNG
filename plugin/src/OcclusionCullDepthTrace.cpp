// [Probe] OcclusionCullDepthTrace: see OcclusionCullDepthTrace.h.

#include "OcclusionCullDepthTrace.h"

#include "DeviceCallCensus.h"
#include "DrawKindCensus.h"

#include "Memory.h"
#include "OcclusionCull.h"
#include "OcclusionCullDepthTraceLogic.h"
#include "OcclusionCullGuard.h"
#include "OcclusionRectDevice.h"

#include <cstring>
#include <d3d9.h>
#include <intrin.h>
#include <windows.h>

namespace obng::plugin {

namespace {

namespace dt = occlusion_cull::depth_trace;

// IDirect3DDevice9's method table (d3d9.h).
constexpr UInt32 kSlotClear = 43;
constexpr UInt32 kSlotDrawPrimitive = 81;
constexpr UInt32 kSlotDrawIndexedPrimitive = 82;
constexpr UInt32 kSlotDrawPrimitiveUP = 83;
constexpr UInt32 kSlotDrawIndexedPrimitiveUP = 84;
constexpr UInt32 kPassIdGlobal = 0x00B42E90;  // what DrawRenderPass publishes (re/functions/0x007A9820.md)
constexpr UInt32 kMaxCalls = 8000;
constexpr UInt32 kStackWords = 96;
constexpr UInt32 kPassesBeforeRead = 2;

using ClearFn = HRESULT(__stdcall*)(IDirect3DDevice9*, DWORD, const D3DRECT*, DWORD, D3DCOLOR, float, DWORD);
using DrawFn = HRESULT(__stdcall*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT);
using IndexedFn = HRESULT(__stdcall*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
using DrawUpFn = HRESULT(__stdcall*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, const void*, UINT);
using IndexedUpFn = HRESULT(__stdcall*)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT, UINT, const void*, D3DFORMAT, const void*, UINT);

dt::Settings g_settings;
LogFn g_log = nullptr;
IDirect3DDevice9* g_device = nullptr;
IDirect3DStateBlock9* g_block = nullptr;
ClearFn g_clear = nullptr;
DrawFn g_draw = nullptr;
IndexedFn g_indexed = nullptr;
DrawUpFn g_drawUp = nullptr;
IndexedUpFn g_indexedUp = nullptr;
bool g_hooked = false;
bool g_hookFailed = false;
bool g_tracing = false;  // inside a traced pass's finish
bool g_busy = false;     // the trace's own draws
bool g_pending = false;  // a traced pass's counts are not read yet
UInt32 g_waited = 0;
UInt32 g_frame = 0;
UInt32 g_traced = 0;
D3DVIEWPORT9 g_port{};
UInt32 g_geometry = 0;
UInt32 g_sinceNoted = 0;
dt::Draw* g_calls = nullptr;  // kMaxCalls of them, made when the trace is asked for
IDirect3DQuery9* (*g_queries)[dt::kControls] = nullptr;
UInt32 g_count = 0;
UInt32 g_dropped = 0;
// The target pass (OcclusionCullDepthTraceTargets).
bool g_targetMode = false;
dt::Target g_targets[dt::kMaxTargets];
UInt32 g_targetCount = 0;
UInt32 g_requestFrame = 0;
dt::Target g_again[dt::kMaxTargets];  // OcclusionCullDepthTraceTargetPassAgain's targets
UInt32 g_againCount = 0;
bool g_onlyCovered = false;  // a pass of the targets again: a line only for one covered whole
UInt32 g_targetFrom[dt::kMaxTargets] = {};  // the call each target was handed over before
char g_targetName[64] = "";                 // [Probe] OcclusionCullDepthTraceTargetName
UInt32 g_testsAfter = 0xFFFFFFFFu;  // the last call before the tests went out
IDirect3DQuery9* (*g_targetQueries)[dt::kMaxTargets] = nullptr;

UInt32 Handle(IUnknown* object) {
	const UInt32 handle = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(object));
	if (object != nullptr) {
		object->Release();
	}
	return handle;
}

void ReadStates(IDirect3DDevice9* device, dt::Draw* d) {
	const struct {
		D3DRENDERSTATETYPE state;
		std::uint32_t* out;
	} states[] = {
	    {D3DRS_ZENABLE, &d->zEnable},           {D3DRS_ZWRITEENABLE, &d->zWrite},       {D3DRS_ZFUNC, &d->zFunc},
	    {D3DRS_COLORWRITEENABLE, &d->colourWrite}, {D3DRS_ALPHABLENDENABLE, &d->blend},  {D3DRS_SRCBLEND, &d->srcBlend},
	    {D3DRS_DESTBLEND, &d->destBlend},       {D3DRS_ALPHATESTENABLE, &d->alphaTest}, {D3DRS_ALPHAREF, &d->alphaRef},
	    {D3DRS_STENCILENABLE, &d->stencil},
	};
	for (const auto& s : states) {
		DWORD value = 0;
		device->GetRenderState(s.state, &value);
		*s.out = value;
	}
	D3DVIEWPORT9 port{};
	device->GetViewport(&port);
	d->port[0] = port.X;
	d->port[1] = port.Y;
	d->port[2] = port.Width;
	d->port[3] = port.Height;
	d->minZ = port.MinZ;
	d->maxZ = port.MaxZ;
	IDirect3DSurface9* surface = nullptr;
	d->target = SUCCEEDED(device->GetRenderTarget(0, &surface)) ? Handle(surface) : 0;
	surface = nullptr;
	d->depthSurface = SUCCEEDED(device->GetDepthStencilSurface(&surface)) ? Handle(surface) : 0;
	IDirect3DVertexShader9* vertexShader = nullptr;
	d->vertexShader = SUCCEEDED(device->GetVertexShader(&vertexShader)) ? Handle(vertexShader) : 0;
	IDirect3DPixelShader9* pixelShader = nullptr;
	d->pixelShader = SUCCEEDED(device->GetPixelShader(&pixelShader)) ? Handle(pixelShader) : 0;
}

// The target pass: a quad over each target's rectangle at its depth.
void IssueTargets(IDirect3DDevice9* device, UInt32 index) {
	g_block->Capture();
	occlusion_device::SetTestState(device);
	device->SetViewport(&g_port);
	for (UInt32 t = 0; t < g_targetCount; ++t) {
		if (index < g_targetFrom[t]) {
			continue;
		}
		IDirect3DQuery9*& query = g_targetQueries[index][t];
		if (query == nullptr && FAILED(device->CreateQuery(D3DQUERYTYPE_OCCLUSION, &query))) {
			query = nullptr;
			continue;
		}
		const dt::Target& r = g_targets[t];
		const float z = r.depth;
		const float vertices[6][4] = {{r.left, r.top, z, 1.0f},  {r.right, r.top, z, 1.0f},    {r.left, r.bottom, z, 1.0f},
		                              {r.right, r.top, z, 1.0f}, {r.right, r.bottom, z, 1.0f}, {r.left, r.bottom, z, 1.0f}};
		query->Issue(D3DISSUE_BEGIN);
		device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 2, vertices, 4 * sizeof(float));
		query->Issue(D3DISSUE_END);
	}
	g_block->Apply();
}

// The control rectangles over the left eye's port into this call's queries.
void IssueControls(IDirect3DDevice9* device, UInt32 index) {
	if (g_targetMode) {
		IssueTargets(device, index);
		return;
	}
	const float left = static_cast<float>(g_port.X);
	const float top = static_cast<float>(g_port.Y);
	const float right = left + static_cast<float>(g_port.Width);
	const float bottom = top + static_cast<float>(g_port.Height);
	g_block->Capture();
	occlusion_device::SetTestState(device);
	device->SetViewport(&g_port);
	for (UInt32 i = 0; i < dt::kControls; ++i) {
		IDirect3DQuery9*& query = g_queries[index][i];
		if (query == nullptr && FAILED(device->CreateQuery(D3DQUERYTYPE_OCCLUSION, &query))) {
			query = nullptr;
			continue;
		}
		const float z = dt::kDepths[i];
		const float vertices[6][4] = {{left, top, z, 1.0f},  {right, top, z, 1.0f},    {left, bottom, z, 1.0f},
		                              {right, top, z, 1.0f}, {right, bottom, z, 1.0f}, {left, bottom, z, 1.0f}};
		query->Issue(D3DISSUE_BEGIN);
		device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 2, vertices, 4 * sizeof(float));
		query->Issue(D3DISSUE_END);
	}
	g_block->Apply();
}

// After a device call of the traced pass: its states, who made it, and the controls.
void Note(IDirect3DDevice9* device, dt::Call call, UInt32 primitives, const UInt32* stack, const char* label) {
	if (!g_tracing || g_busy || device != g_device) {
		return;
	}
	if (g_count >= kMaxCalls) {
		++g_dropped;
		return;
	}
	g_busy = true;
	dt::Draw& d = g_calls[g_count];
	d = dt::Draw{};
	d.call = call;
	d.primitives = primitives;
	if (stack != nullptr) {
		d.caller = stack[0];
		const UInt32* const base = reinterpret_cast<const UInt32*>(reinterpret_cast<const NT_TIB*>(NtCurrentTeb())->StackBase);
		UInt32 words = kStackWords;
		if (stack + 1 + words > base) {
			words = stack + 1 < base ? static_cast<UInt32>(base - (stack + 1)) : 0;
		}
		d.siteCount = dt::Sites(
		    stack + 1, words, [](std::uint32_t address) { return reinterpret_cast<const std::uint8_t*>(static_cast<std::uintptr_t>(address) - 7); },
		    d.sites, dt::kSites);
	}
	ReadStates(device, &d);
	d.passId = *reinterpret_cast<volatile const UInt32*>(static_cast<std::uintptr_t>(kPassIdGlobal)) & 0xFFFFu;
	if (label != nullptr) {
		std::strncpy(d.name, label, sizeof(d.name) - 1);
	} else if (g_geometry != 0) {
		char name[occlusion::kNameWidth];
		OcclusionCullReadName(g_geometry, name);
		std::strncpy(d.name, name, sizeof(d.name) - 1);
		d.sinceNoted = ++g_sinceNoted;
	}
	IssueControls(device, g_count);
	++g_count;
	g_busy = false;
}

HRESULT __stdcall HookedClear(IDirect3DDevice9* self, DWORD count, const D3DRECT* rects, DWORD flags, D3DCOLOR colour, float z, DWORD stencil) {
	const HRESULT result = g_clear(self, count, rects, flags, colour, z, stencil);
	Note(self, dt::Call::kClear, flags, static_cast<const UInt32*>(_AddressOfReturnAddress()), nullptr);
	return result;
}

HRESULT __stdcall HookedDraw(IDirect3DDevice9* self, D3DPRIMITIVETYPE type, UINT start, UINT primitives) {
	const HRESULT result = g_draw(self, type, start, primitives);
	Note(self, dt::Call::kDraw, primitives, static_cast<const UInt32*>(_AddressOfReturnAddress()), nullptr);
	return result;
}

HRESULT __stdcall HookedIndexed(IDirect3DDevice9* self, D3DPRIMITIVETYPE type, INT base, UINT minIndex, UINT vertices, UINT start, UINT primitives) {
	const HRESULT result = g_indexed(self, type, base, minIndex, vertices, start, primitives);
	Note(self, dt::Call::kIndexed, primitives, static_cast<const UInt32*>(_AddressOfReturnAddress()), nullptr);
	return result;
}

HRESULT __stdcall HookedDrawUp(IDirect3DDevice9* self, D3DPRIMITIVETYPE type, UINT primitives, const void* data, UINT stride) {
	const HRESULT result = g_drawUp(self, type, primitives, data, stride);
	Note(self, dt::Call::kDrawUp, primitives, static_cast<const UInt32*>(_AddressOfReturnAddress()), nullptr);
	return result;
}

HRESULT __stdcall HookedIndexedUp(IDirect3DDevice9* self, D3DPRIMITIVETYPE type, UINT minIndex, UINT vertices, UINT primitives, const void* indices,
                                  D3DFORMAT format, const void* data, UINT stride) {
	const HRESULT result = g_indexedUp(self, type, minIndex, vertices, primitives, indices, format, data, stride);
	Note(self, dt::Call::kIndexedUp, primitives, static_cast<const UInt32*>(_AddressOfReturnAddress()), nullptr);
	return result;
}

template <class Fn>
bool HookSlot(void** table, UInt32 slot, Fn hook, Fn* original) {
	*original = reinterpret_cast<Fn>(table[slot]);
	void* value = reinterpret_cast<void*>(hook);
	return SafeWrite(static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&table[slot])), &value, sizeof(value));
}

void EnsureHooks(IDirect3DDevice9* device) {
	if (g_hooked || g_hookFailed) {
		return;
	}
	void** table = *reinterpret_cast<void***>(device);
	g_hooked = HookSlot(table, kSlotClear, &HookedClear, &g_clear) && HookSlot(table, kSlotDrawPrimitive, &HookedDraw, &g_draw) &&
	           HookSlot(table, kSlotDrawIndexedPrimitive, &HookedIndexed, &g_indexed) && HookSlot(table, kSlotDrawPrimitiveUP, &HookedDrawUp, &g_drawUp) &&
	           HookSlot(table, kSlotDrawIndexedPrimitiveUP, &HookedIndexedUp, &g_indexedUp);
	g_hookFailed = !g_hooked;
	g_log(g_hooked ? "Probe: depth trace - the device's Clear and four draw entries hooked in its method table at %p"
	               : "Probe: depth trace - the device's method table at %p could not be written; nothing is traced",
	      static_cast<void*>(table));
}

// The module an address lies in, as its file's name, and the address's offset in it.
void ModuleOf(UInt32 address, char* name, std::size_t size, UInt32* offset) {
	HMODULE module = nullptr;
	char path[MAX_PATH] = "";
	if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
	                        reinterpret_cast<LPCSTR>(static_cast<std::uintptr_t>(address)), &module) ||
	    module == nullptr || GetModuleFileNameA(module, path, sizeof(path)) == 0) {
		std::snprintf(name, size, "?");
		*offset = address;
		return;
	}
	const char* file = std::strrchr(path, '\\');
	std::snprintf(name, size, "%s", file != nullptr ? file + 1 : path);
	*offset = address - static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(module));
}

// The target pass's counts read and a line a target written.
void ReadAndLogTargets() {
	static UInt32 s_counts[kMaxCalls];
	static bool s_read[kMaxCalls];
	UInt32 covered = 0;
	for (UInt32 t = 0; t < g_targetCount; ++t) {
		const UInt32 from = g_targetFrom[t] < g_count ? g_targetFrom[t] : g_count;
		for (UInt32 i = from; i < g_count; ++i) {
			DWORD pixels = 0;
			s_read[i] = g_targetQueries[i][t] != nullptr && g_targetQueries[i][t]->GetData(&pixels, sizeof(pixels), D3DGETDATA_FLUSH) == S_OK;
			s_counts[i] = pixels;
		}
		const UInt32 testsAfter = g_testsAfter >= from ? g_testsAfter - from : 0;
		const dt::TargetCovers c = dt::CoversOf(s_counts + from, s_read + from, g_count - from, g_testsAfter == 0xFFFFFFFFu ? 0xFFFFFFFFu : testsAfter);
		if (g_testsAfter != 0xFFFFFFFFu && from > g_testsAfter) {
			continue;  // handed over after the tests went out: nothing to say
		}
		if (g_onlyCovered) {
			covered += c.readAtTests && c.atTests == 0 ? 1 : 0;
			if (!c.readAtTests || c.atTests != 0) {
				continue;
			}
		}
		const dt::Target& r = g_targets[t];
		char name[occlusion::kNameWidth];
		char parent[occlusion::kNameWidth];
		OcclusionCullReadName(r.geometry, name);
		UInt32 parentObject = 0;
		__try {
			parentObject = *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(r.geometry + 0x1C));
		} __except (EXCEPTION_EXECUTE_HANDLER) {
			parentObject = 0;
		}
		OcclusionCullReadName(parentObject, parent);
		char line[1800];
		int at = std::snprintf(line, sizeof(line),
		                       "Probe: depth trace pass %u target %u 0x%08X '%s' in '%s' - rectangle %.0f,%.0f-%.0f,%.0f at depth %.6f: handed over before "
		                       "call %u, %u samples free after it%s, %u when the tests went out (after call %u of %u)%s; %u call(s) covered %u samples before them:",
		                       g_frame, t, r.geometry, name, parent, static_cast<double>(r.left), static_cast<double>(r.top), static_cast<double>(r.right),
		                       static_cast<double>(r.bottom), static_cast<double>(r.depth), from, c.first, c.readFirst ? "" : " (not read)", c.atTests,
		                       g_testsAfter < g_count ? g_testsAfter : g_count - 1, g_count, c.readAtTests ? "" : " (not read)", c.covers, c.coveredBefore);
		for (UInt32 k = 0; k < c.namedCount && at > 0 && static_cast<std::size_t>(at) < sizeof(line); ++k) {
			const dt::Draw& d = g_calls[from + c.named[k].call];
			char module[64];
			UInt32 offset = 0;
			ModuleOf(d.caller, module, sizeof(module), &offset);
			at += std::snprintf(line + at, sizeof(line) - static_cast<std::size_t>(at), " call %u %s \"%s\" pass id %u from %s+%X Z %u write %u alpha test %u (-%u);",
			                    from + c.named[k].call, dt::CallName(d.call), d.name, d.passId, module, offset, d.zEnable, d.zWrite, d.alphaTest, c.named[k].samples);
		}
		g_log("%s", line);
	}
	if (g_onlyCovered) {
		g_log("Probe: depth trace pass %u - the targets again: %u of %u covered whole when the tests went out", g_frame, covered, g_targetCount);
	}
}

// The traced pass's counts read and its lines written.
void ReadAndLog() {
	g_pending = false;
	if (g_targetMode) {
		ReadAndLogTargets();
		g_log("Probe: depth trace pass %u (targets) - %u device calls inside the finish, %u beyond the trace's room", g_frame, g_count, g_dropped);
		return;
	}
	UInt32 lines = 0;
	for (UInt32 i = 0; i < g_count; ++i) {
		dt::Draw& d = g_calls[i];
		for (UInt32 c = 0; c < dt::kControls; ++c) {
			DWORD pixels = 0;
			d.read[c] = g_queries[i][c] != nullptr && g_queries[i][c]->GetData(&pixels, sizeof(pixels), D3DGETDATA_FLUSH) == S_OK;
			d.pixels[c] = pixels;
		}
		const dt::Draw* previous = i != 0 ? &g_calls[i - 1] : nullptr;
		if (!dt::Worth(previous, d)) {
			continue;
		}
		char module[64];
		dt::Draw shown = d;
		ModuleOf(d.caller, module, sizeof(module), &shown.caller);
		char line[900];
		dt::Format(g_frame, i, shown, previous, module, line, sizeof(line));
		g_log("%s", line);
		++lines;
	}
	g_log("Probe: depth trace pass %u - %u device calls inside the finish, %u with a line, %u beyond the trace's room", g_frame, g_count, lines, g_dropped);
}

}  // namespace

void InstallOcclusionCullDepthTrace(const char* iniPath, LogFn log) {
	g_log = log;
	g_settings.passes = GetPrivateProfileIntA("Probe", "OcclusionCullDepthTrace", 0, iniPath);
	g_settings.every = GetPrivateProfileIntA("Probe", "OcclusionCullDepthTraceEvery", 300, iniPath);
	g_settings.from = GetPrivateProfileIntA("Probe", "OcclusionCullDepthTraceFrom", 0, iniPath);
	g_settings.targets = GetPrivateProfileIntA("Probe", "OcclusionCullDepthTraceTargets", 0, iniPath);
	GetPrivateProfileStringA("Probe", "OcclusionCullDepthTraceTargetName", "", g_targetName, sizeof(g_targetName), iniPath);
	if (g_settings.passes != 0 || g_settings.targets != 0) {
		g_calls = new dt::Draw[kMaxCalls];
		g_queries = new IDirect3DQuery9*[kMaxCalls][dt::kControls]();
	}
	if (g_settings.targets != 0) {
		g_targetQueries = new IDirect3DQuery9*[kMaxCalls][dt::kMaxTargets]();
		log("Probe: depth trace - target passes for the pop probe, %u a session: after every device call of the pass after a cell change "
		    "the samples of up to %u objects made in the change's pass not yet covered nearer than their bound are counted",
		    g_settings.targets, dt::kMaxTargets);
	}
	if (g_settings.passes != 0) {
		log("Probe: depth trace - %u eye passes, one in %u from pass %u: after every device call of the finish the left eye's pixels at or beyond "
		    "depth 0.99 and 1 are counted (needs [Route] OcclusionCull)",
		    g_settings.passes, g_settings.every, g_settings.from);
	}
}

void OcclusionCullDepthTraceBegin(void* device, UInt32 frame, UInt32 x, UInt32 y, UInt32 width, UInt32 height) {
	DeviceCallCensusAttach(device);  // [Probe] DeviceCallCensus wraps the device once
	DrawKindCensusPassBegin(frame);  // the eye pass's begin for [Probe] DrawKindCensus too (OcclusionCull.cpp may not grow)
	if ((g_settings.passes == 0 && g_settings.targets == 0) || device == nullptr) {
		return;
	}
	auto* const d3d = static_cast<IDirect3DDevice9*>(device);
	if (d3d != g_device) {
		std::memset(g_queries, 0, sizeof(IDirect3DQuery9*) * kMaxCalls * dt::kControls);
		if (g_targetQueries != nullptr) {
			std::memset(g_targetQueries, 0, sizeof(IDirect3DQuery9*) * kMaxCalls * dt::kMaxTargets);
		}
		g_block = nullptr;
		g_pending = false;
		g_device = d3d;
	}
	EnsureHooks(d3d);
	if (!g_hooked) {
		return;
	}
	if (g_pending) {
		if (++g_waited >= kPassesBeforeRead) {
			ReadAndLog();
		}
		return;
	}
	const bool targetPass = g_settings.targets != 0 && g_requestFrame == frame;
	if (!targetPass && !dt::Due(frame, g_settings, g_traced)) {
		return;
	}
	g_targetMode = targetPass;
	if (targetPass) {
		g_targetCount = 0;  // handed over during the pass (OcclusionCullDepthTraceAddTarget), or the same again
		g_onlyCovered = g_againCount != 0;
		for (UInt32 t = 0; t < g_againCount; ++t) {
			g_targets[t] = g_again[t];
			g_targetFrom[t] = 0;
		}
		g_targetCount = g_againCount;
		g_againCount = 0;
		g_requestFrame = 0;
		--g_settings.targets;
	}
	g_testsAfter = 0xFFFFFFFFu;
	if (g_block == nullptr && (FAILED(d3d->CreateStateBlock(D3DSBT_ALL, &g_block)) || g_block == nullptr)) {
		g_block = nullptr;
		return;
	}
	++g_traced;
	g_frame = frame;
	g_count = 0;
	g_dropped = 0;
	g_geometry = 0;
	g_sinceNoted = 0;
	g_port = D3DVIEWPORT9{x, y, width, height, 0.0f, 1.0f};
	g_tracing = true;
	Note(d3d, dt::Call::kClear, 0, nullptr, "(the finish begins)");
}

void OcclusionCullDepthTraceEnd() {
	DrawKindCensusPassEnd();
	if (g_tracing) {
		g_tracing = false;
		g_pending = true;
		g_waited = 0;
	}
}

void OcclusionCullDepthTraceGeometry(UInt32 geometry) {
	if (g_tracing) {
		g_geometry = geometry;
		g_sinceNoted = 0;
	}
}

void OcclusionCullDepthTraceRelease() {
	for (UInt32 i = 0; g_targetQueries != nullptr && i < kMaxCalls; ++i) {
		for (IDirect3DQuery9*& query : g_targetQueries[i]) {
			if (query != nullptr) {
				query->Release();
				query = nullptr;
			}
		}
	}
	for (UInt32 i = 0; g_queries != nullptr && i < kMaxCalls; ++i) {
		for (IDirect3DQuery9*& query : g_queries[i]) {
			if (query != nullptr) {
				query->Release();
				query = nullptr;
			}
		}
	}
	if (g_block != nullptr) {
		g_block->Release();
		g_block = nullptr;
	}
	g_tracing = false;
	g_pending = false;
}

void OcclusionCullDepthTraceTargetPass(UInt32 frame) {
	if (g_settings.targets != 0) {
		g_requestFrame = frame;
		g_againCount = 0;
	}
}

void OcclusionCullDepthTraceTargetPassAgain(UInt32 frame, const dt::Target* targets, UInt32 count) {
	if (g_settings.targets == 0 || targets == nullptr || count == 0 || g_pending || g_tracing) {
		return;
	}
	g_againCount = count < dt::kMaxTargets ? count : dt::kMaxTargets;
	std::memcpy(g_again, targets, sizeof(dt::Target) * g_againCount);
	g_requestFrame = frame;
}

bool OcclusionCullDepthTraceAddTarget(const dt::Target& target) {
	if (!g_tracing || !g_targetMode || g_targetCount >= dt::kMaxTargets) {
		return false;
	}
	g_targets[g_targetCount] = target;
	g_targetFrom[g_targetCount] = g_count;  // counted from the next call on
	++g_targetCount;
	return true;
}

bool OcclusionCullDepthTraceTargetsWanted() { return g_settings.targets != 0; }

const char* OcclusionCullDepthTraceTargetName() { return g_targetName; }

void OcclusionCullDepthTraceTestsOut() {
	if (g_tracing && g_testsAfter == 0xFFFFFFFFu) {
		g_testsAfter = g_count != 0 ? g_count - 1 : 0;
	}
}

void OcclusionCullLogSurfaces(void* device, UInt32 frame, const char* when, LogFn log) {
	auto* const d3d = static_cast<IDirect3DDevice9*>(device);
	D3DSURFACE_DESC target{};
	D3DSURFACE_DESC depth{};
	bool haveTarget = false;
	bool haveDepth = false;
	IDirect3DSurface9* surface = nullptr;
	if (SUCCEEDED(d3d->GetRenderTarget(0, &surface)) && surface != nullptr) {
		haveTarget = SUCCEEDED(surface->GetDesc(&target));
		surface->Release();
	}
	surface = nullptr;
	if (SUCCEEDED(d3d->GetDepthStencilSurface(&surface)) && surface != nullptr) {
		haveDepth = SUCCEEDED(surface->GetDesc(&depth));
		surface->Release();
	}
	D3DVIEWPORT9 port{};
	const bool havePort = SUCCEEDED(d3d->GetViewport(&port));
	DWORD zEnable = 0;
	d3d->GetRenderState(D3DRS_ZENABLE, &zEnable);
	log("Route: occlusion cull trace pass %u %s - target %ux%u format %u samples %u (%s), depth %ux%u format %u samples %u (%s), viewport %lu,%lu "
	    "%lux%lu z %.2f..%.2f (%s), ZENABLE %lu",
	    frame, when, target.Width, target.Height, static_cast<unsigned>(target.Format), static_cast<unsigned>(target.MultiSampleType),
	    haveTarget ? "read" : "none", depth.Width, depth.Height, static_cast<unsigned>(depth.Format), static_cast<unsigned>(depth.MultiSampleType),
	    haveDepth ? "read" : "none", port.X, port.Y, port.Width, port.Height, static_cast<double>(port.MinZ), static_cast<double>(port.MaxZ),
	    havePort ? "read" : "none", static_cast<unsigned long>(zEnable));
}

}  // namespace obng::plugin
