// The eye constants trace (EyeConstantsTrace.h): the device's registers
// read back around a routed draw's eye switch, and the line per shader class
// and pass. Taken out of RouteStereoDraw.cpp unchanged.

#include "EyeConstantsTrace.h"

#include <cstdio>
#include <initializer_list>

#include "OcclusionProbe.h"
#include "StereoEyeSwitchLogic.h"

namespace obng::plugin {

namespace {

namespace eye = stereo_eye_switch;

constexpr std::uint32_t kTraceFrameEvery = 16;
constexpr std::uint32_t kRendererDeviceOffset = 0x280;                 // re/functions/0x00762640.md, xOBSE
constexpr std::uint32_t kDeviceGetVertexShaderOffset = 0x174;          // slot 93, d3d9.h
constexpr std::uint32_t kDeviceGetVertexShaderConstantFOffset = 0x17C;  // slot 95, d3d9.h
constexpr std::uint32_t kReleaseOffset = 0x08;                         // IUnknown::Release
using GetVertexShaderConstantFFn = std::int32_t(__stdcall*)(void* device, std::uint32_t start, float* data, std::uint32_t count);
using GetVertexShaderFn = std::int32_t(__stdcall*)(void* device, void** shader);
using ReleaseFn = std::uint32_t(__stdcall*)(void* self);

LogFn g_log = nullptr;
bool g_on = false;
std::uint32_t g_traceFrames = 0;
bool g_traceFrame = false;
eye_trace::ClassBook g_traceBook;

template <class T>
T ReadAt(std::uintptr_t address) {
	return *reinterpret_cast<volatile const T*>(address);
}

std::uint32_t VtableSlot(std::uint32_t object, std::uint32_t slotOffset) {
	return ReadAt<std::uint32_t>(ReadAt<std::uint32_t>(object) + slotOffset);
}

// One line per constant map of a shader: every live entry as
// register x count : type nibble / predefined id.
void LogShaderMaps(std::uint32_t shader) {
	for (const std::uint32_t mapOffset : {eye::kShaderMapAOffset, eye::kShaderMapBOffset}) {
		const std::uint32_t map = shader != 0 ? ReadAt<std::uint32_t>(shader + mapOffset) : 0u;
		if (map == 0) {
			continue;
		}
		char line[1200];
		int used = std::snprintf(line, sizeof(line), "Route: eye constants -   map +%02X (vtable %08X) entries register x count : type/id -", mapOffset,
		                         ReadAt<std::uint32_t>(map));
		const std::uint32_t entries = ReadAt<std::uint32_t>(map + 0x10);
		const std::uint32_t count = ReadAt<std::uint16_t>(map + 0x16);
		for (std::uint32_t i = 0; entries != 0 && i < count && used > 0 && used < static_cast<int>(sizeof(line)) - 40; ++i) {
			const std::uint32_t entry = ReadAt<std::uint32_t>(entries + 4 * i);
			if (entry == 0) {
				continue;
			}
			if (ReadAt<std::uint8_t>(entry + 0x08) == 0) {
				break;
			}
			used += std::snprintf(line + used, sizeof(line) - static_cast<std::size_t>(used), " c%dx%u:%X/%u",
			                      static_cast<int>(ReadAt<std::uint32_t>(entry + 0x1C)), ReadAt<std::uint32_t>(entry + 0x20),
			                      ReadAt<std::uint32_t>(entry + 0x14) >> 28, ReadAt<std::uint32_t>(entry + 0x10) & 0xFFFFu);
		}
		g_log("%s", line);
	}
}

// What the view re-apply had to work with when the second eye's draw has no
// register of its own: the pass object and its two programs, each map's last
// program, and whether the device has a vertex shader bound at all
// (GetVertexShader; null is the fixed-function pipeline, which takes the
// view from SetTransform).
void LogReapplyInputs(const EyeConstantsTrace& trace, std::uint32_t shader) {
	const std::uint32_t pass = ReadAt<std::uint32_t>(shader + eye::kShaderPassObjectOffset);
	const std::uint32_t mapA = ReadAt<std::uint32_t>(shader + eye::kShaderMapAOffset);
	const std::uint32_t mapB = ReadAt<std::uint32_t>(shader + eye::kShaderMapBOffset);
	const std::uint32_t device = ReadAt<std::uint32_t>(trace.renderer + kRendererDeviceOffset);
	void* bound = nullptr;
	reinterpret_cast<GetVertexShaderFn>(VtableSlot(device, kDeviceGetVertexShaderOffset))(reinterpret_cast<void*>(static_cast<std::uintptr_t>(device)),
	                                                                                      &bound);
	if (bound != nullptr) {
		reinterpret_cast<ReleaseFn>(VtableSlot(static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(bound)), kReleaseOffset))(bound);
	}
	g_log("Route: eye constants -   shader %08X, pass object %08X with programs %08X / %08X, map +2C's last program %08X, map +30's %08X; "
	      "the device's vertex shader %08X",
	      shader, pass, pass != 0 ? ReadAt<std::uint32_t>(pass + eye::kPassProgramAOffset) : 0u,
	      pass != 0 ? ReadAt<std::uint32_t>(pass + eye::kPassProgramBOffset) : 0u, mapA != 0 ? ReadAt<std::uint32_t>(mapA + 0x20) : 0u,
	      mapB != 0 ? ReadAt<std::uint32_t>(mapB + 0x20) : 0u, static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(bound)));
}

}  // namespace

void EyeConstantsTrace::Read(int slot) {
	const std::uint32_t device = ReadAt<std::uint32_t>(renderer + kRendererDeviceOffset);
	reinterpret_cast<GetVertexShaderConstantFFn>(VtableSlot(device, kDeviceGetVertexShaderConstantFOffset))(
	    reinterpret_cast<void*>(static_cast<std::uintptr_t>(device)), 0, c[slot], eye_trace::kRegisters);
	taken[slot] = true;
}

void InstallEyeConstantsTrace(bool on, LogFn log) {
	g_on = on;
	g_log = log;
}

void EyeConstantsTraceFrame() {
	g_traceFrame = g_on && g_traceFrames++ % kTraceFrameEvery == 0;
}

bool TraceThisDraw(bool eyesKnown, bool viewportOnly) {
	return g_on && g_traceFrame && eyesKnown && !viewportOnly;
}

void FinishTrace(const EyeConstantsTrace& trace, const char* route, std::uint32_t geometry, std::uint32_t shader, bool restoreExpected) {
	if (!trace.on || !trace.taken[0] || !trace.taken[1] || !trace.taken[2]) {
		return;
	}
	const std::uint32_t vtable = shader != 0 ? ReadAt<std::uint32_t>(shader) : 0u;
	const std::uint32_t passIndex = shader != 0 ? ReadAt<std::uint32_t>(shader + eye::kShaderPassIndexOffset) : 0u;
	const std::uint64_t changed = eye_trace::ChangedRegisters(trace.c[0], trace.c[1]);
	const std::uint64_t left = eye_trace::ChangedRegisters(trace.c[0], trace.c[2]);
	const std::uint32_t key = ((vtable - 0x00A80000u) & 0x1FFFFu) | (passIndex << 17);
	const bool firstOfClass = g_traceBook.Find(key) == nullptr;
	if (!g_traceBook.Note(key, changed != 0, !restoreExpected || left == 0)) {
		return;
	}
	char name[48];
	ReadObjectName(geometry, name, sizeof(name));
	char changedText[200];
	char leftText[200];
	eye_trace::FormatRegisters(changed, changedText, sizeof(changedText));
	eye_trace::FormatRegisters(left, leftText, sizeof(leftText));
	g_log("Route: eye constants - %s, shader class %08X pass %u, \"%s\" (%08X): the second eye's draw has its own %s; after the switch back "
	      "differing from before: %s%s",
	      route, vtable, passIndex, name, geometry, changedText, leftText, changed == 0 ? " - NO REGISTER OF ITS OWN" : "");
	if (firstOfClass || changed == 0) {
		LogShaderMaps(shader);
	}
	if (changed == 0 && shader != 0) {
		LogReapplyInputs(trace, shader);
	}
}

}  // namespace obng::plugin
