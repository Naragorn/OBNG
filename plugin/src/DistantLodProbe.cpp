#include "DistantLodProbe.h"

#include <windows.h>

#include "StepHooks.h"

namespace obng::plugin {

namespace {

// Read in the reconstructed source (re/tes4decomp-public, PC1.2.1 markers): the TES singleton's pointer 0x00B333A0,
// its distant grid at +0x04 and its interior cell at +0x34; GridArray's dimension at +0x0C and GridDistantArray's
// slots at +0x10, a slot 0x10 bytes (attached +0x00, node +0x04); NiTMapBase's count at +0x0C.
constexpr UInt32 kTesPointer = 0x00B333A0;
constexpr UInt32 kPlacedMap = 0x00B2C33C;
constexpr UInt32 kShapeMap = 0x00B2C34C;
constexpr UInt32 kGeometryCount = 0x00B42D5C;

struct State {
	UInt32 inside, nodes, attached, placed, shapes, geometry, objects;
	bool operator==(const State& other) const {
		return inside == other.inside && nodes == other.nodes && attached == other.attached && placed == other.placed && shapes == other.shapes &&
		       geometry == other.geometry && objects == other.objects;
	}
};

LogFn g_log = nullptr;
DWORD g_next = 0;
State g_last{~0u, 0, 0, 0, 0, 0, 0};

UInt32 At(UInt32 address) {
	return *reinterpret_cast<const UInt32*>(address);
}

void BeforeStep() {
	const DWORD now = GetTickCount();
	if (static_cast<LONG>(now - g_next) < 0) {
		return;
	}
	g_next = now + 1000;
	const UInt32 tes = At(kTesPointer);
	if (tes == 0) {
		return;
	}
	State state{At(tes + 0x34) != 0 ? 1u : 0u, 0, 0, At(kPlacedMap + 0x0C), At(kShapeMap + 0x0C), At(kGeometryCount), 0};
	const UInt32 grid = At(tes + 0x04);
	UInt32 dimension = 0;
	if (grid != 0) {
		dimension = At(grid + 0x0C);
		const UInt32 slots = At(grid + 0x10);
		for (UInt32 i = 0, n = slots != 0 ? dimension * dimension : 0; i < n; ++i) {
			const UInt32 node = At(slots + i * 0x10 + 0x04);
			state.nodes += node != 0;
			// NiNode's children +0xAC (an NiTArray: its count of filled places at +0x0C): what hangs under the slot.
			state.objects += node != 0 ? *reinterpret_cast<const UInt16*>(node + 0xAC + 0x0C) : 0;
			state.attached += *reinterpret_cast<const UInt8*>(slots + i * 0x10) != 0;
		}
	}
	if (state == g_last) {
		return;
	}
	g_last = state;
	g_log("Probe: distant view - the player is %s; of %u slots %u carry a node and %u are attached; the shader's caches hold %u placed copies and "
	      "%u shapes, geometry count %u; %u objects hang under the slots' nodes",
	      state.inside != 0 ? "inside" : "outside", dimension * dimension, state.nodes, state.attached, state.placed, state.shapes, state.geometry, state.objects);
}

}  // namespace

void InstallDistantLodProbe(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	if (GetPrivateProfileIntA("Probe", "DistantLod", 0, iniPath) == 0) {
		return;
	}
	g_log = log;
	if (AddStepHook(&BeforeStep, "the distant view's count", log)) {
		log("Probe: distant view - what the game holds of it is logged when it changes");
	}
}

}  // namespace obng::plugin
