#include "GrassAllAround.h"

#include <windows.h>

#include "CodeWriter.h"
#include "GrassAllAroundLogic.h"
#include "GrassSweep.h"
#include "Memory.h"

namespace obng::plugin {
namespace {

// Oblivion 1.2.416 disassembly and OBVR's GrassCone.h / GrassConeTest.
// Patch only the camera's call. OBVR can still instrument the entry in
// either load order. Widening the cone twice gives the same angle.
constexpr UInt32 kCall = 0x0066C162;
constexpr UInt32 kBuild = 0x004EBDA0;
constexpr UInt8 kOriginal[] = {0xE8, 0x39, 0xFC, 0xE7, 0xFF};
using Build = void(__cdecl*)(float, float, float, float, float, float, float);

bool g_widen = false, g_sweep = false;

void __cdecl BuildAround(float x, float y, float z, float dx, float dy, float dz, float cone) {
	const bool owner = g_sweep && BeginGrassSweep();
	reinterpret_cast<Build>(kBuild)(x, y, z, dx, dy, dz, g_widen ? grass_all_around::Cone(cone) : cone);
	if (owner) EndGrassSweep();
}

}  // namespace

void InstallGrassAllAround(const char* iniPath, LogFn log) {
	if (!iniPath) return;
	g_widen = GetPrivateProfileIntA("Fix", "GrassAllAround", 1, iniPath) == 1;
	const auto sweep = GetPrivateProfileIntA("Route", "GrassSweep", 0, iniPath);
	if (!g_widen && !sweep) return;
	if (!Verify(kCall, kOriginal, sizeof(kOriginal))) {
		log("GrassAllAround and GrassSweep off, camera call at 0x0066C162 has changed");
		return;
	}
	UInt8 bytes[sizeof(kOriginal)];
	CodeWriter writer(bytes, sizeof(bytes), kCall);
	writer.CallRelative(reinterpret_cast<UInt32>(&BuildAround));
	if (writer.Overflowed() || writer.Size() != sizeof(bytes) || !SafeWrite(kCall, bytes, sizeof(bytes))) {
		log("GrassAllAround and GrassSweep off, could not redirect the camera call");
		return;
	}
	if (g_widen) log("Fix: GrassAllAround enabled at 0x0066C162");
	if (sweep) g_sweep = InstallGrassSweep(iniPath, log, sweep);
}

}  // namespace obng::plugin
