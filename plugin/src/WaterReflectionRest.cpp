#include "WaterReflectionRest.h"

#include <windows.h>

#include <d3d9.h>
#include <intrin.h>

#include <cstring>

#include "EntryDetour.h"
#include "Memory.h"
#include "engine/render/WaterReflectionRestLogic.h"

namespace obng::plugin {

namespace {

namespace rest = obng::engine::render::water_reflection_rest;

// Read 2026-12-27 in the instructions and in tes4decomp TESWater.cpp / WaterShader.cpp, which agree.
constexpr UInt32 kRender = 0x0049BEF0;    // TESWaterSystem::RenderWaterGroupStencil: thiscall(camera, scene), RET 8; one caller, 0x0049E9BF
constexpr UInt8 kRenderBytes[] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0};              // push ebp; mov ebp,esp; and esp,-10h
constexpr UInt32 kPipeline = 0x007DCBD0;  // WaterShader::UpdatePipeline: thiscall(seven arguments), RET 1Ch; vtable 0x00A9170C
constexpr UInt8 kPipelineBytes[] = {0x6A, 0xFF, 0x68, 0xD8, 0xF1, 0x9C, 0x00};      // push -1; push 009CF1D8h
constexpr UInt32 kAfterDraw = 0x007DB160;  // WaterShader::PostRender, the step after the device's draw: thiscall(eight arguments), RET 20h
constexpr UInt8 kAfterDrawBytes[] = {0xA1, 0x28, 0xF9, 0xB3, 0x00};                 // mov eax,[00B3F928h]
constexpr UInt32 kRendererGlobal = 0x00B3F928;
constexpr UInt32 kRendererDevice = 0x280;  // the renderer's device (OcclusionCull.cpp)
constexpr UInt32 kDeviceResetSlot = 16;   // IDirect3DDevice9::Reset, d3d9.h
constexpr UInt32 kWorldRotation = 0x64;   // NiAVObject's world transform: rotation, then the translation +0x88 (ActorShadowRest.cpp)
constexpr UInt32 kWorldTranslation = 0x88;

using RenderFn = void(__fastcall*)(void* self, void* edx, UInt32 camera, UInt32 scene);
using PipelineFn = UInt32(__fastcall*)(void* self, void* edx, UInt32, UInt32, UInt32, UInt32, UInt32, UInt32, UInt32);
using AfterDrawFn = UInt32(__fastcall*)(void* self, void* edx, UInt32, UInt32, UInt32, UInt32, UInt32, UInt32, UInt32, UInt32);

using ResetFn = HRESULT(__stdcall*)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*);

rest::Rest g_rest;
rest::Questions g_questions;
IDirect3DQuery9* g_queries[rest::Questions::kRoom] = {};
IDirect3DQuery9* g_open = nullptr;  // between a draw's pipeline step and the step after it
ResetFn g_originalReset = nullptr;
bool g_resetTried = false;
void* g_afterDraw = nullptr;
void* g_render = nullptr;
void* g_pipeline = nullptr;
LogFn g_log = nullptr;
UInt32 g_every = 1;
bool g_alternate = false;
bool g_installed = false;
volatile LONG g_onNow = 1;
unsigned __int64 g_ticks = 0;  // in the game's render, this window
unsigned __int64 g_summaryTsc = 0;
LARGE_INTEGER g_summaryQpc{};

// The answers that are there, in the order asked; an answer that failed counts as water seen.
void ReadAnswers() {
	for (std::uint32_t at = g_questions.Oldest(); at != rest::Questions::kNone; at = g_questions.Oldest()) {
		DWORD pixels = 0;
		const HRESULT answer = g_queries[at]->GetData(&pixels, sizeof(pixels), 0);
		if (answer == S_FALSE) { return; }
		g_questions.Answered();
		if (answer != S_OK || pixels != 0) {
			g_rest.WaterSeen();
		} else {
			++g_rest.counts.unseen;
		}
	}
}

// A device with open queries does not reset: all of them go, and water counts as seen until draws are asked about again.
HRESULT __stdcall HookedReset(IDirect3DDevice9* self, D3DPRESENT_PARAMETERS* parameters) {
	g_open = nullptr;
	g_questions = {};
	for (IDirect3DQuery9*& query : g_queries) {
		if (query != nullptr) { query->Release(); }
		query = nullptr;
	}
	g_rest.WaterSeen();
	return g_originalReset(self, parameters);
}

// Once: a second hook over another's in the same slot would call itself. False: no question may be asked.
bool ResetHooked(IDirect3DDevice9* device) {
	if (g_resetTried) { return g_originalReset != nullptr; }
	g_resetTried = true;
	void** vtable = *reinterpret_cast<void***>(device);
	void* hook = reinterpret_cast<void*>(&HookedReset);
	g_originalReset = reinterpret_cast<ResetFn>(vtable[kDeviceResetSlot]);
	if (SafeWrite(static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&vtable[kDeviceResetSlot])), &hook, sizeof(hook))) { return true; }
	g_originalReset = nullptr;
	g_log("Route: water reflection at rest - the device's Reset could not be hooked: every water draw counts as seen");
	return false;
}

// Asks how many pixels the draw about to come leaves; false when nobody can say.
bool Ask() {
	const std::uint32_t at = g_questions.Next();
	const UInt32 renderer = *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(kRendererGlobal));
	if (at == rest::Questions::kNone || renderer == 0) { return false; }
	if (g_queries[at] == nullptr) {
		auto* device = *reinterpret_cast<IDirect3DDevice9* const*>(static_cast<std::uintptr_t>(renderer + kRendererDevice));
		if (device == nullptr || !ResetHooked(device) || FAILED(device->CreateQuery(D3DQUERYTYPE_OCCLUSION, &g_queries[at]))) {
			g_queries[at] = nullptr;
			return false;
		}
	}
	if (FAILED(g_queries[at]->Issue(D3DISSUE_BEGIN))) { return false; }
	g_open = g_queries[at];
	return true;
}

void EndQuestion() {
	if (g_open == nullptr) { return; }
	g_open->Issue(D3DISSUE_END);
	g_open = nullptr;
	g_questions.Asked();
}

void __fastcall Render(void* self, void* edx, UInt32 camera, UInt32 scene) {
	EndQuestion();
	ReadAnswers();
	rest::Camera now;
	if (camera != 0) {
		std::memcpy(now.rotation, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(camera + kWorldRotation)), sizeof(now.rotation));
		std::memcpy(now.place, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(camera + kWorldTranslation)), sizeof(now.place));
	}
	if (g_rest.Decide(now, g_onNow != 0 && camera != 0 ? g_every : 1) == rest::Why::Rest) { return; }
	const unsigned __int64 t0 = __rdtsc();
	reinterpret_cast<RenderFn>(g_render)(self, edx, camera, scene);
	g_ticks += __rdtsc() - t0;
}

UInt32 __fastcall Pipeline(void* self, void* edx, UInt32 geometry, UInt32 skin, UInt32 data, UInt32 state, UInt32 effects, UInt32 world, UInt32 bound) {
	++g_rest.counts.waterDraws;
	EndQuestion();  // a draw given up after its pipeline step
	if (!Ask()) {
		++g_rest.counts.unasked;
		g_rest.WaterSeen();
	}
	return reinterpret_cast<PipelineFn>(g_pipeline)(self, edx, geometry, skin, data, state, effects, world, bound);
}

UInt32 __fastcall AfterDraw(void* self, void* edx, UInt32 geometry, UInt32 skin, UInt32 partition, UInt32 data, UInt32 state, UInt32 effects, UInt32 world,
                            UInt32 bound) {
	EndQuestion();
	return reinterpret_cast<AfterDrawFn>(g_afterDraw)(self, edx, geometry, skin, partition, data, state, effects, world, bound);
}

}  // namespace

void InstallWaterReflectionRest(const char* iniPath, LogFn log) {
	if (g_installed) { return; }
	const UINT every = GetPrivateProfileIntA("Route", "WaterReflectionEvery", 1, iniPath);
	if (every <= 1) { return; }
	g_log = log;
	g_every = every > 60 ? 60 : every;
	g_alternate = GetPrivateProfileIntA("Route", "WaterReflectionAlternate", 0, iniPath) != 0;
	// The reader first: without it the render must not be left out. Without the step after the draw a question ends at the
	// next water draw or the next frame's render: it counts too many pixels, never too few.
	if (!InstallEntryDetour("WaterShader::PostRender 0x007DB160", kAfterDraw, kAfterDrawBytes, sizeof(kAfterDrawBytes),
	                        reinterpret_cast<const void*>(&AfterDraw), &g_afterDraw, log, DetourRole::Route) ||
	    !InstallEntryDetour("WaterShader::UpdatePipeline 0x007DCBD0", kPipeline, kPipelineBytes, sizeof(kPipelineBytes),
	                        reinterpret_cast<const void*>(&Pipeline), &g_pipeline, log, DetourRole::Route) ||
	    !InstallEntryDetour("TESWaterSystem::RenderWaterGroupStencil 0x0049BEF0", kRender, kRenderBytes, sizeof(kRenderBytes),
	                        reinterpret_cast<const void*>(&Render), &g_render, log, DetourRole::Route)) {
		return;
	}
	g_installed = true;
	g_summaryTsc = __rdtsc();
	QueryPerformanceCounter(&g_summaryQpc);
	log("Route: water reflection at rest - rendered in one frame of %u while no water is seen and the camera rests%s", g_every,
	    g_alternate ? "; alternating: only in every second summary window" : "");
}

void LogWaterReflectionRestSummary() {
	if (!g_installed) { return; }
	const rest::Counts c = g_rest.counts;
	g_rest.counts = {};
	const unsigned __int64 ticks = g_ticks, tsc = __rdtsc();
	g_ticks = 0;
	LARGE_INTEGER qpc{}, frequency{};
	QueryPerformanceCounter(&qpc);
	QueryPerformanceFrequency(&frequency);
	const double ms = 1000.0 * static_cast<double>(qpc.QuadPart - g_summaryQpc.QuadPart) / static_cast<double>(frequency.QuadPart);
	const double perMs = ms > 0.0 ? static_cast<double>(tsc - g_summaryTsc) / ms : 0.0;
	g_summaryTsc = tsc, g_summaryQpc = qpc;
	const unsigned long long frames = c.first + c.water + c.turn + c.camera + c.rest;
	g_log("Route: water reflection at rest (every %u., %s in this window) - %llu frames: %llu left out; rendered %llu for water seen, %llu on their "
	      "turn, %llu for the camera, %llu as the game; %.3f ms a frame in the render; %llu water draws, %llu found hidden, %llu not asked",
	      g_every, g_onNow != 0 ? "on" : "off", frames, c.rest, c.water, c.turn, c.camera, c.first,
	      perMs > 0.0 && frames != 0 ? static_cast<double>(ticks) / perMs / static_cast<double>(frames) : 0.0, c.waterDraws, c.unseen, c.unasked);
	if (g_alternate) { InterlockedExchange(&g_onNow, g_onNow != 0 ? 0 : 1); }
}

}  // namespace obng::plugin
