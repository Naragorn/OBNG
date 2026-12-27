// The second eye through a twin program ([Route] StereoTwin): the device
// port of StereoTwinSwitch.h. A program seen for the first time is asked for
// its byte code (IDirect3DVertexShader9::GetFunction); the patcher's twin
// (StereoTwinPatchLogic.h), or in the clone mode its copy, is made on the
// device and kept. The eye register is c96 (kDefaultEyeRegister: no program
// of the packages reads it - the patcher refuses one that does).
//
// The cache is the render thread's alone: every routed draw runs there
// (StereoEyesApi.h's contract). It holds a reference on every program it
// knows, so no other program can be made at a known one's address while the
// cache keeps it (the grass fix watches CreateVertexShader for that; a second
// hook on the same method-table entry would race the first one's install).
// A twin has an entry of its own that names itself: the switch leaves the
// twin bound after the second eye (StereoTwinSwitch.h), and the next draw
// of the same program finds it bound. The entry also names the original, for
// the code that classifies the bound program (StereoTwinOriginalOf).
// The programs are the shader packages', made once at load: the references
// keep a few hundred of them alive that the game keeps anyway.
//
// The device is the renderer's ([0x00B3F928] - re/functions/0x007C78D0.md,
// OBVR's GameAddresses.h - its +0x280, re/functions/0x00762640.md and
// xOBSE), the projection the renderer's +0x9C0 (0x00762640.md: the matrix
// it gives SetTransform(D3DTS_PROJECTION)).

#include "StereoTwin.h"

#include <windows.h>

#include <d3d9.h>

#include <cstring>
#include <unordered_map>
#include <vector>

#include "StereoTwinPatchLogic.h"

namespace obng::plugin {

StereoTwinDevice g_stereoTwinDevice;

namespace {

namespace st = stereo_twin;

constexpr std::uintptr_t kRendererGlobal = 0x00B3F928;
constexpr std::uintptr_t kRendererDeviceOffset = 0x280;
constexpr std::uintptr_t kRendererProjectionOffset = 0x9C0;
constexpr std::uint32_t kRefusalLines = 8;

struct Entry {
	IDirect3DVertexShader9* program = nullptr;  // the twin, or in the clone mode the copy; null: none
	int projectionRegister = -1;
	IDirect3DVertexShader9* original = nullptr;  // a twin's (or copy's) own entry: the program it was made from
};

st::Mode g_mode = st::Mode::kOff;  // the setting
st::Mode g_now = st::Mode::kOff;   // this summary window's: the setting, or off where it alternates
bool g_alternate = false;
LogFn g_log = nullptr;
st::Counters g_counters;
std::uint32_t g_refusalLines = 0;
std::unordered_map<IDirect3DVertexShader9*, Entry> g_entries;  // nodes: an entry's address stays
bool g_inSecondEye = false;  // between EnterSecondEye and LeaveSecondEye
st::Shift g_secondEye;

// The last program seen at each slot, in front of the map.
struct Front {
	IDirect3DVertexShader9* program = nullptr;
	const Entry* entry = nullptr;
};
constexpr std::size_t kFrontSlots = 256;
Front g_front[kFrontSlots];

constexpr std::size_t FrontSlot(std::uintptr_t program) {
	return (program >> 4 ^ program >> 12) & (kFrontSlots - 1);  // heap blocks: the low bits are alignment
}

template <class T>
T ReadAt(std::uintptr_t address) {
	return *reinterpret_cast<volatile const T*>(address);
}

std::uintptr_t Renderer() {
	return ReadAt<std::uint32_t>(kRendererGlobal);
}

IDirect3DDevice9* Device() {
	const std::uintptr_t renderer = Renderer();
	return renderer != 0 ? reinterpret_cast<IDirect3DDevice9*>(static_cast<std::uintptr_t>(ReadAt<std::uint32_t>(renderer + kRendererDeviceOffset)))
	                     : nullptr;
}

IDirect3DVertexShader9* FromHandle(std::uint32_t handle) {
	return reinterpret_cast<IDirect3DVertexShader9*>(static_cast<std::uintptr_t>(handle));
}

std::uint32_t ToHandle(IDirect3DVertexShader9* program) {
	return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(program));
}

void Refused(const char* what, IDirect3DVertexShader9* program) {
	if (g_refusalLines < kRefusalLines) {
		++g_refusalLines;
		g_log("Route: stereo twin - the vertex program %p %s; its second eye goes today's way", static_cast<void*>(program), what);
	}
}

// The entry for a program seen for the first time.
Entry Make(IDirect3DDevice9* device, IDirect3DVertexShader9* program, bool copy) {
	Entry e;
	UINT size = 0;
	if (FAILED(program->GetFunction(nullptr, &size)) || size < 2 * sizeof(DWORD)) {
		++g_counters.noCode;
		return e;
	}
	std::vector<std::uint32_t> code(size / sizeof(std::uint32_t));
	UINT got = static_cast<UINT>(code.size() * sizeof(std::uint32_t));
	if (FAILED(program->GetFunction(code.data(), &got))) {
		++g_counters.noCode;
		return e;
	}
	std::vector<std::uint32_t> made;
	const st::Patch patch = st::PatchStereoTwin(code.data(), code.size(), st::kDefaultEyeRegister, &made);
	e.projectionRegister = patch.projectionRegister;
	if (patch.verdict != st::Verdict::kPatched) {
		++g_counters.refusedBy[static_cast<std::size_t>(patch.verdict)];
		return e;
	}
	if (copy && !st::CloneProgram(code.data(), code.size(), &made)) {
		++g_counters.createFailed;
		return e;
	}
	IDirect3DVertexShader9* twin = nullptr;
	if (FAILED(device->CreateVertexShader(reinterpret_cast<const DWORD*>(made.data()), &twin)) || twin == nullptr) {
		++g_counters.createFailed;
		Refused(copy ? "was refused its copy by the device" : "was refused its twin by the device", program);
		return e;
	}
	++g_counters.made;
	e.program = twin;
	g_entries.emplace(twin, Entry{twin, e.projectionRegister, program});  // the cache's own: no second reference
	return e;
}

const Entry* Find(IDirect3DVertexShader9* program, bool copy) {
	const auto found = g_entries.find(program);
	if (found != g_entries.end()) {
		return &found->second;
	}
	IDirect3DDevice9* const device = Device();
	if (device == nullptr) {
		return nullptr;
	}
	program->AddRef();  // the cache's reference: the address stays this program's
	return &g_entries.emplace(program, Make(device, program, copy)).first->second;
}

}  // namespace

std::uint32_t StereoTwinDevice::Bound() {
	IDirect3DDevice9* const device = Device();
	IDirect3DVertexShader9* program = nullptr;
	if (device == nullptr || FAILED(device->GetVertexShader(&program)) || program == nullptr) {
		return 0;
	}
	program->Release();  // the device's reference keeps it while it is bound
	return ToHandle(program);
}

st::TwinInfo StereoTwinDevice::Twin(std::uint32_t handle, bool copy) {
	IDirect3DVertexShader9* const program = FromHandle(handle);
	Front& front = g_front[FrontSlot(handle)];
	const Entry* entry = front.program == program ? front.entry : Find(program, copy);
	if (entry == nullptr) {
		return st::TwinInfo{};
	}
	front = Front{program, entry};
	return st::TwinInfo{ToHandle(entry->program), entry->projectionRegister};
}

void StereoTwinDevice::Bind(std::uint32_t handle) {
	IDirect3DDevice9* const device = Device();
	if (device != nullptr) {
		device->SetVertexShader(FromHandle(handle));
	}
}

void StereoTwinDevice::EnterSecondEye(const float d[4]) {
	IDirect3DDevice9* const device = Device();
	if (device != nullptr) {
		device->SetVertexShaderConstantF(st::kDefaultEyeRegister, d, 1);
	}
	std::memcpy(g_secondEye.d, d, sizeof(g_secondEye.d));
	g_inSecondEye = true;
}

// Zero into the eye register: the twin stays bound and draws, for the next
// draw's first eye or anything else, what its program draws.
void StereoTwinDevice::LeaveSecondEye() {
	IDirect3DDevice9* const device = Device();
	if (device != nullptr) {
		static constexpr float kZero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
		device->SetVertexShaderConstantF(st::kDefaultEyeRegister, kZero, 1);
	}
	g_inSecondEye = false;
}

std::uint32_t StereoTwinOriginalOf(std::uint32_t program) {
	const auto found = g_entries.find(FromHandle(program));
	return found != g_entries.end() && found->second.original != nullptr ? ToHandle(found->second.original) : program;
}

bool StereoTwinSecondEye(st::Shift* shift) {
	if (g_inSecondEye) {
		*shift = g_secondEye;
	}
	return g_inSecondEye;
}

void StereoTwinDevice::Projection(float out[16]) {
	const std::uintptr_t renderer = Renderer();
	for (int i = 0; i < 16; ++i) {
		out[i] = renderer != 0 ? ReadAt<float>(renderer + kRendererProjectionOffset + 4 * static_cast<std::uintptr_t>(i)) : 0.0f;
	}
}

void InstallStereoTwin(int mode, bool alternate, LogFn log) {
	g_log = log;
	g_mode = g_now = st::ModeOf(mode);
	g_alternate = alternate;
	if (g_mode != st::Mode::kOff) {
		log("Route: stereo twin %s - the eye register c%u, the check's tolerance %.0f %% of D", st::ModeName(g_mode), st::kDefaultEyeRegister,
		    static_cast<double>(st::kCheckTolerance * 100.0f));
	}
}

st::Mode StereoTwinMode() {
	return g_now;
}

st::Counters* StereoTwinCounters() {
	return &g_counters;
}

void FlushStereoTwinSummary(LogFn log) {
	if (g_mode == st::Mode::kOff) {
		return;
	}
	char line[1200];
	st::FormatCounters(g_mode, g_counters, line, sizeof(line));
	g_counters.ResetWindow();
	log("%s", line);
	if (g_alternate) {
		log("Route: stereo twin alternates - %s in this window", g_now == st::Mode::kOff ? "off" : "on");
		g_now = g_now == st::Mode::kOff ? g_mode : st::Mode::kOff;
	}
}

}  // namespace obng::plugin
