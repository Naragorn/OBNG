#include "UnusedBones.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "engine/scene/SceneUpdate.h"
#include "engine/scene/UnusedBonesLogic.h"

namespace obng::plugin {
namespace {
namespace su = obng::engine::scene::scene_update;
namespace eng = obng::engine::scene::scene_update::engine;

// The names that may be left out, one a line (tools/re/unused-bone-names.py writes them: the installed skeleton's names
// that no skeleton of the game has).
constexpr const char* kBoneNamesFile = "OBNG-unused-bones.txt";
constexpr std::uint32_t kNameOffset = 0x08;            // NiObjectNET's name, a char* (OBVR GameAddresses.h kNiObjectNameOffset; CrashLogger prints it as "Name")
constexpr std::uint32_t kControllerNextOffset = 0x34;  // NiTimeController's next (read 0x0047C930: the chain's walk)
bool g_skip = false, g_count = false;
std::unordered_set<std::string> g_names;

// Since the last summary: orders built that have unused bones, their entries, the unused ones, the controllers in their
// chains, those with a property list; and the unused bones over the routed calls.
std::atomic<long long> g_orders{}, g_entries{}, g_unused{}, g_controllers{}, g_withProperties{}, g_leftOut{};
constexpr unsigned kClasses = 8;
SRWLOCK g_classLock = SRWLOCK_INIT;
UInt32 g_class[kClasses] = {};  // the controllers' vtables
long long g_classCount[kClasses] = {};

bool g_fingers = false, g_alternate = false;
std::atomic<bool> g_fingersNow{};
// Since the start: orders with fingers at rest, orders without equipment that have none, fingers given back to the
// animation by a rebuild, and how often the engine had switched them on again. Since the last summary: those at rest.
std::atomic<unsigned> g_fingerOrders{}, g_noFingerOrders{}, g_givenBack{}, g_engineOn{};
std::atomic<long long> g_fingersRested{};
// The actors whose fingers were put to rest here, by root: only theirs are given back, not the ones the engine's own
// levels of detail hold. Under the orders' lock, as every call for an order.
std::unordered_set<su::Handle> g_restedRoots;

struct EngineBones {
	const std::unordered_set<su::Handle>& skinned;
	std::string_view Name(su::Handle h) const {
		const char* name = reinterpret_cast<const char*>(eng::Dword(h, kNameOffset));
		return name ? std::string_view(name) : std::string_view();
	}
	bool MayBeUnused(su::Handle h) const { return g_names.count(std::string(Name(h))) != 0; }
	bool HasCollision(su::Handle h) const { return eng::Dword(h, eng::kCollisionObjectOffset) != 0; }
	bool IsSkinBone(su::Handle h) const { return skinned.count(h) != 0; }
};

std::unordered_set<su::Handle> SkinBones(const su::Order& order) {
	std::unordered_set<su::Handle> skinned;
	for (const su::Entry& e : order.entries) {
		if (e.kind != su::Kind::Geometry && e.kind != su::Kind::GeometryPlain) continue;
		const su::Handle instance = eng::Dword(e.object, eng::kSkinInstanceOffset);
		if (instance == 0) continue;
		skinned.insert(eng::Dword(instance, eng::kSkinRootParentOffset));
		const su::Handle bones = eng::Dword(instance, eng::kSkinBonesOffset);
		const su::Handle data = eng::Dword(instance, eng::kSkinDataOffset);
		const std::uint32_t count = data != 0 && bones != 0 ? eng::Dword(data, eng::kSkinBoneCountOffset) : 0;
		for (std::uint32_t i = 0; i < count && i < 1024; ++i) skinned.insert(eng::Dword(bones, 4 * i));
	}
	return skinned;
}

void CountControllers(su::Handle bone) {
	if (eng::Dword(bone, eng::kPropertyListOffset) != 0) ++g_withProperties;
	unsigned guard = 0;
	for (su::Handle c = eng::Dword(bone, eng::kControllerOffset); c != 0 && guard < 16; c = eng::Dword(c, kControllerNextOffset), ++guard) {
		++g_controllers;
		const UInt32 vtable = eng::Dword(c, 0);
		for (unsigned k = 0; k < kClasses; ++k) {
			if (g_class[k] == vtable || g_class[k] == 0) {
				g_class[k] = vtable;
				++g_classCount[k];
				break;
			}
		}
	}
}

void MarkNamed(su::Order* order, const EngineBones& port) {
	std::vector<std::uint8_t> unused = su::UnusedBones(*order, port);
	const std::size_t n = su::CountUnused(unused);
	if (n == 0) return;
	++g_orders;
	g_entries += static_cast<long long>(order->entries.size());
	g_unused += static_cast<long long>(n);
	AcquireSRWLockExclusive(&g_classLock);
	for (std::size_t i = 0; i < unused.size(); ++i) {
		if (unused[i] != 0) CountControllers(order->entries[i].object);
	}
	ReleaseSRWLockExclusive(&g_classLock);
	order->unusedCount = static_cast<std::uint32_t>(n);
	if (g_skip) order->unused = std::move(unused);
}

bool Animated(su::Handle bone) { return (eng::Word(bone, eng::kFlagsOffset) & su::kFlagVisit) != 0; }
void Animate(su::Handle bone, bool on) {
	const auto flags = eng::Word(bone, eng::kFlagsOffset);
	const auto now = static_cast<std::uint16_t>(on ? flags | su::kFlagVisit : flags & ~su::kFlagVisit);
	std::memcpy(eng::Pointer(bone + eng::kFlagsOffset), &now, sizeof(now));
}

void Rest(su::Order* order, bool rest) {
	for (const std::uint32_t i : order->fingers) {
		order->unused[i] = rest ? 1 : 0;
		Animate(order->entries[i].object, !rest);
	}
}

// The body changed: a finger now in use was at rest before.
void GiveBack(const su::Order& order, const std::vector<std::uint8_t>& resting, const EngineBones& port) {
	bool given = false;
	for (std::size_t i = 0; i < order.entries.size(); ++i) {
		const su::Entry& e = order.entries[i];
		if (e.kind != su::Kind::Node || (!resting.empty() && resting[i] != 0) || !su::IsFinger(port.Name(e.object)) || Animated(e.object)) continue;
		Animate(e.object, true);
		given = true;
	}
	if (given) ++g_givenBack;
}

void MarkFingers(su::Order* order, const EngineBones& port) {
	std::vector<std::uint8_t> resting;
	if (su::FingersMayRest(*order, port)) resting = su::RestingFingers(*order, port);
	bool equipped = false;
	for (std::size_t i = 0; i < order->entries.size(); ++i) {
		const su::Entry& e = order->entries[i];
		if (e.kind != su::Kind::Node) continue;
		equipped = equipped || su::IsEquipmentBone(port.Name(e.object));
		if (!resting.empty() && resting[i] != 0) order->fingers.push_back(static_cast<std::uint32_t>(i));
	}
	if (equipped) return;  // never touched
	if (g_restedRoots.erase(order->root) != 0) GiveBack(*order, resting, port);
	if (order->fingers.empty()) {
		++g_noFingerOrders;
		return;
	}
	++g_fingerOrders;
	if (order->unused.empty()) order->unused.assign(order->entries.size(), 0);
	g_restedRoots.insert(order->root);
	Rest(order, g_fingersNow);
}

// The names file beside this DLL; the number of names read.
std::size_t LoadBoneNames() {
	HMODULE module = nullptr;
	char path[MAX_PATH] = {};
	if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCSTR>(&LoadBoneNames), &module) ||
	    GetModuleFileNameA(module, path, MAX_PATH) == 0) {
		return 0;
	}
	char* slash = std::strrchr(path, '\\');
	if (slash == nullptr) {
		return 0;
	}
	*(slash + 1) = '\0';
	const std::string file = std::string(path) + kBoneNamesFile;
	FILE* in = std::fopen(file.c_str(), "rb");
	if (in == nullptr) {
		return 0;
	}
	char line[160];
	while (std::fgets(line, sizeof(line), in) != nullptr) {
		std::size_t n = std::strlen(line);
		while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r')) {
			line[--n] = '\0';
		}
		if (n > 0) {
			g_names.insert(line);  // as it stands: a name may begin or end with a blank
		}
	}
	std::fclose(in);
	return g_names.size();
}
}  // namespace

void SetUpUnusedBones(const RouteSettings& settings, LogFn log) {
	g_skip = settings.actorUnusedBones;
	g_count = settings.unusedBonesProbe;
	if (g_skip || g_count) {
		const std::size_t names = LoadBoneNames();
		log("Route NiAVObject::Update: unused bones %s - %u names from %s%s", g_skip ? "left out" : "counted only", static_cast<unsigned>(names),
		    kBoneNamesFile, names == 0 ? " (no file or no names: nothing is unused)" : "");
	}
	g_fingers = settings.actorUnusedFingers;
	g_alternate = g_fingers && settings.unusedFingersAlternate;
	g_fingersNow = g_fingers;
	if (g_fingers) {
		log("Route NiAVObject::Update: a creature's unused fingers rest%s", g_alternate ? "; alternating: only in every second summary window" : "");
	}
}

void MarkUnusedBones(su::Order* order) {
	const bool named = (g_skip || g_count) && !g_names.empty();
	if (!named && !g_fingers) return;
	const auto skinned = SkinBones(*order);
	const EngineBones port{skinned};
	if (named) MarkNamed(order, port);
	if (g_fingers) MarkFingers(order, port);
}

void KeepFingersAtRest(su::Order* order) {
	if (order->fingers.empty()) return;
	const std::uint32_t first = order->fingers.front();
	const bool rest = g_fingersNow, rests = order->unused[first] != 0;
	if (rest != rests) {
		Rest(order, rest);
	} else if (rest && Animated(order->entries[first].object)) {
		++g_engineOn;
		Rest(order, true);
	}
}

void CountUnusedBones(const su::Order& order) {
	if (order.unusedCount != 0) g_leftOut += order.unusedCount;
	if (!order.fingers.empty() && order.unused[order.fingers.front()] != 0) g_fingersRested += static_cast<long long>(order.fingers.size());
}

void LogUnusedBones(LogFn log) {
	if (g_skip || g_count) {
		char line[700];
		int at = std::snprintf(line, sizeof(line),
		                       "Route: unused bones (%s) - %lld bones over the routed calls; %lld orders built with unused bones: %lld entries, %lld unused, "
		                       "%lld controllers in their chains, %lld with a property list; the controllers' classes",
		                       g_skip ? "left out" : "counted only", g_leftOut.exchange(0), g_orders.exchange(0), g_entries.exchange(0), g_unused.exchange(0),
		                       g_controllers.exchange(0), g_withProperties.exchange(0));
		AcquireSRWLockExclusive(&g_classLock);
		for (unsigned k = 0; k < kClasses && g_class[k] != 0 && at > 0 && static_cast<std::size_t>(at) < sizeof(line); ++k) {
			at += std::snprintf(line + at, sizeof(line) - at, " %08X:%lld", g_class[k], g_classCount[k]);
		}
		ReleaseSRWLockExclusive(&g_classLock);
		log("%s", line);
	}
	if (g_fingers) {
		const bool wasOn = g_fingersNow;
		if (g_alternate) g_fingersNow = !wasOn;
		log("Route: unused fingers (%s in this window) - %lld at rest over the routed calls; since the start %u bodies with such fingers, %u without, "
		    "%u given them back, %u times switched on again by the engine",
		    wasOn ? "at rest" : "moving", g_fingersRested.exchange(0), g_fingerOrders.load(), g_noFingerOrders.load(), g_givenBack.load(), g_engineOn.load());
	}
}
}  // namespace obng::plugin
