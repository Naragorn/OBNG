#include "LodMergeLook.h"

#include <windows.h>

#include <cstring>

#include "StepHooks.h"

namespace obng::plugin {

namespace {

// [Probe] LodMergeLook=1: once, looks at the distant cell with the most objects and logs what its placed copies are
// made of, for the question whether a merge can read the geometry back: the RTTI names (NiObject vtable +0x04
// GetRTTI, NiRTTI name +0x00), the geometry data's fields (xOBSE NiGeometry.h: vertices +0x08, arrays +0x1C..+0x28,
// format +0x2C, consistency +0x2E), the triangles (+0x40), and the property list (NiAVObject +0x98: an NiTListBase,
// first node +0x04, a node next +0x00 / data +0x08) with each property's type (vtable +0x4C, NiProperty::Type).
constexpr UInt32 kTesPointer = 0x00B333A0;

LogFn g_log = nullptr;
DWORD g_start = 0;
bool g_done = false;

UInt32 At(UInt32 address) {
	return *reinterpret_cast<const UInt32*>(address);
}
UInt16 At16(UInt32 address) {
	return *reinterpret_cast<const UInt16*>(address);
}

const char* RttiName(UInt32 object) {
	using Fn = UInt32(__thiscall*)(UInt32);
	const UInt32 rtti = reinterpret_cast<Fn>(At(At(object) + 0x04))(object);
	return rtti != 0 ? reinterpret_cast<const char*>(At(rtti)) : "?";
}

UInt32 PropertyType(UInt32 property) {
	using Fn = UInt32(__thiscall*)(UInt32);
	return reinterpret_cast<Fn>(At(At(property) + 0x4C))(property);
}

void LookGeometry(UInt32 geometry, int depth) {
	const UInt32 data = At(geometry + 0xB4);
	char props[512] = "";
	for (UInt32 node = At(geometry + 0x98 + 0x04); node != 0; node = At(node)) {
		const UInt32 p = At(node + 0x08);
		if (p == 0) {
			continue;
		}
		char one[96];
		UInt32 extra = 0;
		if (PropertyType(p) == 6) {
			// NiTexturingProperty: maps NiTArray at +0x1C (data +0x04), a map's texture +0x08.
			const UInt32 maps = At(p + 0x1C + 0x04);
			const UInt32 base = maps != 0 ? At(maps) : 0;
			extra = base != 0 ? At(base + 0x08) : 0;
		}
		wsprintfA(one, " %s(t%u f%04X x%08X)", RttiName(p), PropertyType(p), At16(p + 0x18), extra);
		if (std::strlen(props) + std::strlen(one) < sizeof(props)) {
			std::strcat(props, one);
		}
	}
	g_log("Probe: LodMergeLook %*s%s at %08X shader %08X data %s: v%u tri%u vtx%08X nrm%08X col%08X tex%08X fmt%04X cons%04X keep%02X agd%08X;%s",
	      depth * 2, "", RttiName(geometry), geometry, At(geometry + 0xBC), data != 0 ? RttiName(data) : "-", data != 0 ? At16(data + 0x08) : 0,
	      data != 0 ? At16(data + 0x40) : 0, data != 0 ? At(data + 0x1C) : 0, data != 0 ? At(data + 0x20) : 0, data != 0 ? At(data + 0x24) : 0,
	      data != 0 ? At(data + 0x28) : 0, data != 0 ? At16(data + 0x2C) : 0, data != 0 ? At16(data + 0x2E) : 0,
	      data != 0 ? *reinterpret_cast<const UInt8*>(data + 0x30) : 0, data != 0 ? At(data + 0x34) : 0, props);
}

void Look(UInt32 object, int depth, int& budget) {
	if (object == 0 || budget <= 0) {
		return;
	}
	--budget;
	const char* name = RttiName(object);
	if (std::strstr(name, "Tri") != nullptr) {
		LookGeometry(object, depth);
		return;
	}
	const UInt32 children = At(object + 0xAC + 0x04);
	const UInt16 count = At16(object + 0xAC + 0x0C);
	g_log("Probe: LodMergeLook %*s%s at %08X, %u children, flags %04X, translate %d %d %d, scale %d%%", depth * 2, "", name, object, count,
	      At16(object + 0x18), static_cast<int>(*reinterpret_cast<const float*>(object + 0x54)),
	      static_cast<int>(*reinterpret_cast<const float*>(object + 0x58)), static_cast<int>(*reinterpret_cast<const float*>(object + 0x5C)),
	      static_cast<int>(*reinterpret_cast<const float*>(object + 0x60) * 100.0f));
	const UInt16 capacity = At16(object + 0xAC + 0x08);
	for (UInt16 i = 0; i < capacity && children != 0 && depth < 4; ++i) {
		Look(At(children + i * 4), depth + 1, budget);
	}
}

void BeforeStep() {
	if (g_done) {
		return;
	}
	const UInt32 tes = At(kTesPointer);
	if (tes == 0 || At(tes + 0x34) != 0) {
		return;
	}
	const UInt32 grid = At(tes + 0x04);
	const UInt32 slots = grid != 0 ? At(grid + 0x10) : 0;
	if (slots == 0) {
		return;
	}
	const UInt32 n = At(grid + 0x0C) * At(grid + 0x0C);
	UInt32 best = 0, bestCount = 0, total = 0;
	for (UInt32 i = 0; i < n; ++i) {
		const UInt32 node = At(slots + i * 0x10 + 0x04);
		const UInt16 count = node != 0 ? At16(node + 0xAC + 0x0C) : 0;
		total += count;
		if (count > bestCount) {
			best = node;
			bestCount = count;
		}
	}
	if (total < 1000) {
		g_start = 0;
		return;
	}
	if (g_start == 0) {
		g_start = GetTickCount();
		return;
	}
	if (GetTickCount() - g_start < 15000) {
		return;
	}
	g_done = true;
	g_log("Probe: LodMergeLook - %u objects under the slots; the fullest slot node %08X holds %u", total, best, bestCount);
	int budget = 60;
	Look(best, 0, budget);
}

}  // namespace

void InstallLodMergeLook(const char* iniPath, LogFn log) {
	if (iniPath == nullptr || GetPrivateProfileIntA("Probe", "LodMergeLook", 0, iniPath) == 0) {
		return;
	}
	g_log = log;
	AddStepHook(&BeforeStep, "the distant cells' make-up", log);
}

}  // namespace obng::plugin
