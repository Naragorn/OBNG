#include "DirectDrawCensus.h"

#include <windows.h>

#include <d3d9.h>

#include <memory>

#include "DirectDrawCensusLogic.h"

namespace obng::plugin {

bool g_directDrawCensusActive = false;

namespace {

namespace dc = obng::plugin::direct_draw_census;

constexpr UInt32 kDevice = 0x280;     // the renderer's device (RouteStereoDraw.cpp)
constexpr UInt32 kModelData = 0xB4;   // NiGeometry's model data
constexpr UInt32 kShader = 0xBC;      // NiGeometry's shader

std::unique_ptr<dc::Census> g_census;
LogFn g_log = nullptr;
CRITICAL_SECTION g_lock;  // the summary's thread against the render thread; only taken in a census pass

UInt32 At(UInt32 address) { return address != 0 ? *reinterpret_cast<const volatile UInt32*>(static_cast<std::uintptr_t>(address)) : 0; }

// The device hands out a reference; the identity is all that is kept.
template <class T>
UInt32 IdentityAndRelease(T* object) {
	if (object != nullptr) { object->Release(); }
	return static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(object));
}

}  // namespace

void InstallDirectDrawCensus(const char* iniPath, LogFn log) {
	if (iniPath == nullptr || GetPrivateProfileIntA("Probe", "DirectDrawCensus", 0, iniPath) == 0 || g_census) { return; }
	InitializeCriticalSection(&g_lock);
	g_census = std::make_unique<dc::Census>();
	g_log = log;
	log("Probe: direct draws on - one eye pass in %u, what the direct draws share (geometry, programs, textures) and which constants do not",
	    static_cast<unsigned>(dc::kEvery));
}

void DirectDrawCensusPassBegin(UInt32 frame) {
	if (!g_census || !g_census->Due(frame)) { return; }
	EnterCriticalSection(&g_lock);
	g_census->Begin();
	g_directDrawCensusActive = true;
}

void DirectDrawCensusPassEnd() {
	if (!g_directDrawCensusActive) { return; }
	g_directDrawCensusActive = false;
	g_census->End();
	LeaveCriticalSection(&g_lock);
}

void DirectDrawCensusRead(void* renderer, UInt32 geometry, bool strips) {
	auto* const device = reinterpret_cast<IDirect3DDevice9*>(static_cast<std::uintptr_t>(At(static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(renderer)) + kDevice)));
	if (device == nullptr || geometry == 0) { return; }
	dc::Draw d;
	d.strips = strips;
	d.data = At(geometry + kModelData);
	d.shaderClass = At(At(geometry + kShader));
	IDirect3DVertexShader9* vertex = nullptr;
	IDirect3DPixelShader9* pixel = nullptr;
	device->GetVertexShader(&vertex);
	device->GetPixelShader(&pixel);
	d.vertexProgram = IdentityAndRelease(vertex);
	d.pixelProgram = IdentityAndRelease(pixel);
	for (UInt32 i = 0; i < dc::kTextures; ++i) {
		IDirect3DBaseTexture9* texture = nullptr;
		device->GetTexture(i, &texture);
		d.textures[i] = IdentityAndRelease(texture);
	}
	DWORD reference = 0;
	device->GetRenderState(D3DRS_ALPHAREF, &reference);
	d.alphaReference = reference;
	device->GetVertexShaderConstantF(0, &d.vertex[0][0], dc::kVertexRegisters);
	device->GetPixelShaderConstantF(0, &d.pixel[0][0], dc::kPixelRegisters);
	g_census->Note(d);
}

void LogDirectDrawCensusSummary() {
	if (!g_census || g_log == nullptr) { return; }
	EnterCriticalSection(&g_lock);
	for (std::size_t i = 0; i < g_census->Classes(); ++i) {
		char line[1800];
		g_census->Format(i, line, sizeof(line));
		g_log("%s", line);
	}
	g_census->NextWindow();
	LeaveCriticalSection(&g_lock);
}

}  // namespace obng::plugin
