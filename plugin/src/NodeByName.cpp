#include "NodeByName.h"

#include <windows.h>

#include "engine/scene/NodeByNameLogic.h"
#include "engine/scene/SceneUpdate.h"

namespace obng::plugin {

namespace {

namespace nn = obng::engine::scene::node_by_name;
namespace eng = obng::engine::scene::scene_update::engine;

// Read 2026-12-22 in Oblivion.exe 1.2.0.416 (objdump): NiNode::GetObjectByName 0x0070AC00, __thiscall(node; const char*
// name), RET 4: `push ebx; mov ebx,[esp+8]; push edi`. Named by tes4decomp (NiNode.cpp:849).
constexpr UInt32 kNodeGetObjectByName = 0x0070AC00;
constexpr UInt32 kObjectGetObjectByName = 0x007073F0;
constexpr UInt8 kNodeGetObjectByNameBytes[] = {0x53, 0x8B, 0x5C, 0x24, 0x08, 0x57};
constexpr UInt32 kSlotGetObjectByName = 0x58;
constexpr UInt32 kNameOffset = 0x08;

using GetObjectByNameFn = void*(__thiscall*)(void* self, const char* name);

LogFn g_log = nullptr;
int g_setting = 0;
void* g_original = nullptr;
volatile LONG64 g_searches = 0, g_differ = 0;

struct EnginePort {
	nn::Kind KindOf(nn::Handle h) const {
		const UInt32 fn = eng::Slot(h, kSlotGetObjectByName);
		return fn == kNodeGetObjectByName ? nn::Kind::Node : fn == kObjectGetObjectByName ? nn::Kind::Leaf : nn::Kind::Other;
	}
	const char* Name(nn::Handle h) const { return static_cast<const char*>(eng::Pointer(eng::Dword(h, kNameOffset))); }
	std::uint32_t Slots(nn::Handle h) const { return eng::Word(h, eng::kChildSlotsOffset); }
	nn::Handle Child(nn::Handle h, std::uint32_t i) const { return eng::Dword(eng::Dword(h, eng::kChildrenOffset), 4 * i); }
	nn::Handle Ask(nn::Handle h, const char* name) const {
		const auto fn = reinterpret_cast<GetObjectByNameFn>(eng::Slot(h, kSlotGetObjectByName));
		return static_cast<nn::Handle>(reinterpret_cast<std::uintptr_t>(fn(eng::Pointer(h), name)));
	}
};

void* __fastcall Routed(void* self, void* /*edx*/, const char* name) {
	EnginePort port;
	return eng::Pointer(nn::Find(port, static_cast<nn::Handle>(reinterpret_cast<std::uintptr_t>(self)), name));
}

// The original asks a child node through this entry again, so every node below is a search of its own that is compared.
void* __fastcall Compared(void* self, void* /*edx*/, const char* name) {
	void* theirs = reinterpret_cast<GetObjectByNameFn>(g_original)(self, name);
	void* ours = Routed(self, nullptr, name);
	InterlockedIncrement64(&g_searches);
	if (ours != theirs && InterlockedIncrement64(&g_differ) <= 10) {
		g_log("Route: node by name - DIFFERENT for \"%s\" under %p: the game %p, OBNG %p", name != nullptr ? name : "(none)", self, theirs, ours);
	}
	return theirs;
}

}  // namespace

void InstallNodeByName(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	const int setting = GetPrivateProfileIntA("Route", "NodeByName", 0, iniPath);
	if (setting != 1 && setting != 2) {
		return;
	}
	g_log = log;
	const void* replacement = setting == 1 ? reinterpret_cast<const void*>(&Routed) : reinterpret_cast<const void*>(&Compared);
	if (!InstallEntryDetour("NiNode::GetObjectByName 0x0070AC00 (node by name)", kNodeGetObjectByName, kNodeGetObjectByNameBytes,
	                        sizeof(kNodeGetObjectByNameBytes), replacement, &g_original, log, setting == 1 ? DetourRole::Route : DetourRole::Shadow)) {
		return;
	}
	g_setting = setting;
	log("Route: node by name - %s", setting == 1 ? "on: OBNG's walk searches a model's nodes by name" : "check: the game's walk decides, OBNG's is compared");
}

void LogNodeByNameSummary() {
	if (g_setting != 2 || g_log == nullptr) {
		return;
	}
	g_log("Route: node by name (check) - since the start %lld searches compared, %lld different", InterlockedAdd64(&g_searches, 0),
	      InterlockedAdd64(&g_differ, 0));
}

}  // namespace obng::plugin
