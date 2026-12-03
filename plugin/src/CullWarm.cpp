// [Route] CullWarm: see CullWarmLogic.h.
#include "CullWarm.h"

#include <windows.h>

#include <cstdlib>

#include "CullWarmLogic.h"
#include "StepHooks.h"

namespace obng::plugin {

namespace {

namespace cw = obng::plugin::cull_warm;

// Read 2026-12-03 in the instructions (objdump of Oblivion.exe 1.2.0.416):
constexpr UInt32 kCullerCamera = 0x0C;        // NiCullingProcess: its camera (0x0070E043)
constexpr UInt32 kCullerPlanes = 0x2C;        // six planes of 16 bytes (0x0070DFD8)
constexpr UInt32 kCullerActivePlanes = 0x8C;  // their active bits (0x0070DFB4)
constexpr UInt32 kCameraWorldTranslate = 0x88;  // NiAVObject's world transform at +0x64 (0x0070E053), its translation after the rotation
constexpr UInt32 kObjectFlags = 0x18;         // bit 0: app-culled (NiAVObject::Cull 0x007073D0)
constexpr UInt16 kFlagLit = 0x80;             // its lights are made (RegisterObject 0x007AD270 sets it; UpdateWorldBound 0x00722AA0 clears it on a moved bound)
constexpr UInt32 kObjectBound = 0x20;         // the world bound: centre, radius at +0x0C (0x0070DFF6, NiBound::WhichSide 0x0047DA70)
constexpr UInt32 kSlotOnVisible = 0x7C;       // the vtable's OnVisible (0x0070DFC8)
constexpr UInt32 kNodeChildren = 0xB0;        // NiNode's child array (NiNode::OnVisible 0x0070AB60)
constexpr UInt32 kNodeChildCount = 0xB6;      // its size, 16 bits (0x0070AB52)
constexpr UInt32 kGeometryData = 0xB4;        // NiGeometry's model data (0x007227D3)
constexpr UInt32 kGeometrySkin = 0xB8;        // its skin instance (0x007227E5)
constexpr UInt32 kDataBuffer = 0x38;          // NiGeometryData's renderer buffer data (0x00778E0C)

// NiCullingProcess::Append 0x0070E1A0 (the geometry's OnVisible calls it): hooked in mode 1 only.
constexpr UInt32 kAppend = 0x0070E1A0;
constexpr UInt8 kAppendBytes[] = {0x56, 0x8B, 0x71, 0x08, 0x85, 0xF6};  // push esi; mov esi,[ecx+8]; test esi,esi

using AppendFn = void(__fastcall*)(void* self, void* edx, UInt32 geometry);
using OnVisibleFn = void(__thiscall*)(UInt32 object, void* culler);

cw::Mode g_mode = cw::Mode::kOff;
cw::State g_state;
LogFn g_log = nullptr;
AppendFn g_append = nullptr;
UInt32 g_appended = 0;

template <class T>
T At(UInt32 address) {
	return *reinterpret_cast<const volatile T*>(static_cast<std::uintptr_t>(address));
}

struct GamePort {
	void* culler;

	bool AppCulled(UInt32 object) { return (At<UInt8>(object + kObjectFlags) & 1u) != 0; }
	UInt32 OnVisible(UInt32 object) { return At<UInt32>(At<UInt32>(object) + kSlotOnVisible); }
	float Radius(UInt32 object) { return At<float>(object + kObjectBound + 0x0C); }
	void Centre(UInt32 object, float out[3]) {
		for (UInt32 k = 0; k < 3; ++k) {
			out[k] = At<float>(object + kObjectBound + 4 * k);
		}
	}
	UInt32 ChildCount(UInt32 node) { return At<UInt32>(node + kNodeChildren) != 0 ? At<UInt16>(node + kNodeChildCount) : 0; }
	UInt32 Child(UInt32 node, UInt32 i) { return At<UInt32>(At<UInt32>(node + kNodeChildren) + 4 * i); }
	bool Skinned(UInt32 geometry) { return At<UInt32>(geometry + kGeometrySkin) != 0; }
	bool Cold(UInt32 geometry, bool unlitIsCold) {
		const UInt32 data = At<UInt32>(geometry + kGeometryData);
		return data != 0 && (At<UInt32>(data + kDataBuffer) == 0 || (unlitIsCold && (At<UInt16>(geometry + kObjectFlags) & kFlagLit) == 0));
	}
	void Hand(UInt32 geometry) { reinterpret_cast<OnVisibleFn>(static_cast<std::uintptr_t>(OnVisible(geometry)))(geometry, culler); }
};

bool RejectedByFrustum(void* culler, UInt32 object) {
	const UInt32 self = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(culler));
	const UInt32 active = At<UInt32>(self + kCullerActivePlanes);
	if (active == 0) {
		return false;
	}
	float planes[cw::kPlanes][4];
	for (UInt32 i = 0; i < cw::kPlanes * 4; ++i) {
		planes[i / 4][i % 4] = At<float>(self + kCullerPlanes + 4 * i);
	}
	float centre[3];
	GamePort port{culler};
	port.Centre(object, centre);
	return cw::Rejected(active, planes, centre, port.Radius(object));
}

// Under SEH: a layout read wrongly must not end the game; the route goes off instead.
bool WarmGuarded(void* culler, UInt32 object) {
	__try {
		const UInt32 self = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(culler));
		const UInt32 camera = At<UInt32>(self + kCullerCamera);
		if (camera == 0) {
			return true;
		}
		for (UInt32 k = 0; k < 3; ++k) {
			g_state.eye[k] = At<float>(camera + kCameraWorldTranslate + 4 * k);
		}
		GamePort port{culler};
		cw::WarmRejected(port, object, &g_state);
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

void __fastcall AppendNoted(void* self, void* /*edx*/, UInt32 geometry) {
	g_appended = geometry;
	g_append(self, nullptr, geometry);
}

void BeforeStep() {
	g_state.NewFrame();
}

}  // namespace

void CullWarmVisit(void* culler, UInt32 object, bool eyeWalk, CullVisitOriginal original) {
	if (g_mode == cw::Mode::kOff || !eyeWalk || object == 0) {
		original(culler, nullptr, object);
		return;
	}
	const bool rejected = RejectedByFrustum(culler, object);
	if (g_mode == cw::Mode::kVerify) {
		const bool geometry = cw::KindOf(At<UInt32>(At<UInt32>(object) + kSlotOnVisible)) == cw::Kind::kGeometry;
		g_appended = 0;
		original(culler, nullptr, object);
		if (geometry) {
			++g_state.counts.verified;
			g_state.counts.mismatches += (g_appended == object) == rejected ? 1u : 0u;
		}
		return;
	}
	original(culler, nullptr, object);  // the engine's own walk, whatever the route thinks
	if (rejected && !WarmGuarded(culler, object)) {
		g_mode = cw::Mode::kOff;
		g_log("Route: cull warm - a read of the scene failed; off for the rest of the session");
	}
}

bool CullWarmDraws(UInt32 geometry) {
	return g_mode == cw::Mode::kOn && g_state.WarmedThisFrame(geometry);
}

void InstallCullWarm(const char* iniPath, LogFn log) {
	g_mode = cw::ModeOf(static_cast<int>(GetPrivateProfileIntA("Route", "CullWarm", 0, iniPath)));
	if (g_mode == cw::Mode::kOff) {
		return;
	}
	g_log = log;
	cw::Settings& s = g_state.settings;
	s.geometriesAFrame = GetPrivateProfileIntA("Route", "CullWarmAFrame", 8, iniPath);
	s.objectsAFrame = GetPrivateProfileIntA("Route", "CullWarmObjects", 4000, iniPath);
	s.cleanFrames = GetPrivateProfileIntA("Route", "CullWarmCleanFrames", 240, iniPath);
	s.unlitIsCold = GetPrivateProfileIntA("Route", "CullWarmUnlit", 0, iniPath) != 0;
	char text[32] = "";
	GetPrivateProfileStringA("Route", "CullWarmDistance", "10000", text, sizeof(text), iniPath);
	const double distance = std::strtod(text, nullptr);
	s.distance = distance > 0.0 ? static_cast<float>(distance) : 10000.0f;
	if (!AddStepHook(&BeforeStep, "the cull warm's frame", log)) {
		g_mode = cw::Mode::kOff;
		return;
	}
	if (g_mode == cw::Mode::kVerify &&
	    !InstallEntryDetour("NiCullingProcess::Append 0x0070E1A0 (cull warm: the verify mode's witness)", kAppend, kAppendBytes, sizeof(kAppendBytes),
	                        reinterpret_cast<const void*>(&AppendNoted), reinterpret_cast<void**>(&g_append), log, DetourRole::Route)) {
		g_mode = cw::Mode::kOff;
		return;
	}
	if (g_mode == cw::Mode::kVerify) {
		log("Route: cull warm (verify) - the route's frustum test compared with the eye walk's own for every geometry; nothing warmed "
		    "(needs [Route] OcclusionCull with its node cull: the walk's visit is its hook)");
		return;
	}
	log("Route: cull warm (on) - geometry the eye walk rejects by the frustum is drawn ahead while it has no renderer buffer: %u a frame at most, "
	    "within %.0f units, %u objects walked a frame at most (needs [Route] OcclusionCull with its node cull)",
	    s.geometriesAFrame, static_cast<double>(s.distance), s.objectsAFrame);
}

void LogCullWarmSummary() {
	if (g_log == nullptr || (g_mode == cw::Mode::kOff && g_state.counts.frames == 0)) {
		return;
	}
	char line[800];
	cw::FormatSummary(g_state.counts, g_mode == cw::Mode::kVerify ? cw::Mode::kVerify : cw::Mode::kOn, line, sizeof(line));  // read beside the render thread: a frame apart at worst
	g_state.counts = cw::Counts{};
	g_log("%s", line);
}

}  // namespace obng::plugin
