#include "GrassAllAround.h"

#include <windows.h>

#include "CodeWriter.h"
#include "GrassAllAroundLogic.h"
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

void __cdecl BuildAround(float x, float y, float z, float dx, float dy, float dz, float cone) {
	reinterpret_cast<Build>(kBuild)(x, y, z, dx, dy, dz, grass_all_around::Cone(cone));
}

}  // namespace

void InstallGrassAllAround(const char* iniPath, LogFn log) {
	if (!iniPath || GetPrivateProfileIntA("Fix", "GrassAllAround", 1, iniPath) != 1) {
		return;
	}
	if (!Verify(kCall, kOriginal, sizeof(kOriginal))) {
		log("Fix: GrassAllAround off, camera call at 0x0066C162 has changed");
		return;
	}
	UInt8 bytes[sizeof(kOriginal)];
	CodeWriter writer(bytes, sizeof(bytes), kCall);
	writer.CallRelative(reinterpret_cast<UInt32>(&BuildAround));
	if (writer.Overflowed() || writer.Size() != sizeof(bytes) || !SafeWrite(kCall, bytes, sizeof(bytes))) {
		log("Fix: GrassAllAround off, could not redirect the camera call");
		return;
	}
	log("Fix: GrassAllAround enabled at 0x0066C162");
}

}  // namespace obng::plugin
