#include "PowerAttackAnimKeep.h"

#include <windows.h>

#include "Memory.h"
#include "PowerAttackAnimKeepLogic.h"

namespace obng::plugin {

namespace {

namespace pak = obng::plugin::power_attack_anim_keep;

// Read 2026-12-07 (Oblivion.exe.Backup): ReleaseKF 0x00438540 starts push ecx; push esi; push edi; mov edi,[esp+0x10]
// (7 bytes, nothing relative); __thiscall(loader, name, abDelete), RET 8. The loader's first field (+4: the KF map,
// whose vtable +4 is GetAt(name, &out) -> al). An entry is a KFModel: +8 its TESAnimGroup, +0x0C its count.
constexpr UInt8 kEntryBytes[] = {0x51, 0x56, 0x57, 0x8B, 0x7C, 0x24, 0x10};
constexpr UInt32 kKFMapField = 4;  // bytes from the loader
constexpr UInt32 kGetAtSlot = 1;
constexpr UInt32 kEntryGroup = 8;
constexpr UInt32 kEntryCount = 0x0C;
constexpr UInt32 kGroupType = 8;  // the byte 0x0051AC70 returns

using ReleaseFn = void(__thiscall*)(void* loader, const char* name, UInt32 abDelete);
using GetAtFn = UInt8(__thiscall*)(void* map, const char* name, void** out);

pak::Mode g_mode = pak::Mode::kOff;
LogFn g_log = nullptr;
bool g_installed = false;
void* g_original = nullptr;
SRWLOCK g_lock = SRWLOCK_INIT;  // the set and the counts; taken for a delete asked for, never for a plain release
pak::NameSet g_names;
pak::Counts g_counts;

void** TableOf(void* object) {
	return *reinterpret_cast<void***>(object);
}

void Record(pak::Verdict verdict, std::int32_t countBefore, const char* name) {
	AcquireSRWLockExclusive(&g_lock);
	pak::Note(g_counts, verdict, countBefore);
	if (verdict == pak::Verdict::kPowerAttack && pak::WouldDelete(countBefore)) {
		const pak::AddResult added = g_names.Add(name);
		g_counts.names += added == pak::AddResult::kNew ? 1u : 0u;
		g_counts.again += added == pak::AddResult::kKnown ? 1u : 0u;
		g_counts.setFull += added == pak::AddResult::kFull ? 1u : 0u;
	}
	ReleaseSRWLockExclusive(&g_lock);
}

void __fastcall Replacement(void* loader, void*, const char* name, UInt32 abDelete) {
	const ReleaseFn original = reinterpret_cast<ReleaseFn>(g_original);
	if (abDelete == 0 || name == nullptr) {
		original(loader, name, abDelete);  // a decrement only: the game's own, no look up
		return;
	}
	void* map = *reinterpret_cast<void**>(reinterpret_cast<std::uintptr_t>(loader) + kKFMapField);
	void* entry = nullptr;
	if (map == nullptr || reinterpret_cast<GetAtFn>(TableOf(map)[kGetAtSlot])(map, name, &entry) == 0 || entry == nullptr) {
		original(loader, name, abDelete);  // not in the map: the game does nothing
		return;
	}
	const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(entry);
	void* const group = *reinterpret_cast<void* const*>(base + kEntryGroup);
	const std::int32_t countBefore = *reinterpret_cast<const std::int32_t*>(base + kEntryCount);
	const UInt32 type = group != nullptr ? *reinterpret_cast<const UInt8*>(reinterpret_cast<std::uintptr_t>(group) + kGroupType) : 0;
	const pak::Verdict verdict = pak::Classify(true, group != nullptr, type);
	Record(verdict, countBefore, name);
	original(loader, name, pak::DeleteArgument(g_mode, verdict, true));
}

}  // namespace

void InstallPowerAttackAnimKeep(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	const pak::Mode mode = pak::ModeFromIni(static_cast<int>(GetPrivateProfileIntA("Route", "PowerAttackAnimKeep", 0, iniPath)));
	if (mode == pak::Mode::kOff) {
		return;
	}
	g_mode = mode;
	g_log = log;
	g_installed = InstallEntryDetour("the KF release 0x00438540", pak::kReleaseKF, kEntryBytes, sizeof(kEntryBytes), reinterpret_cast<const void*>(&Replacement),
	                                 &g_original, log, DetourRole::Route);
	if (!g_installed) {
		g_mode = pak::Mode::kOff;
		return;
	}
	log(mode == pak::Mode::kKeep
	        ? "Route: power attack anim keep (keep) - a power attack's animation file (group 0x16 - 0x1A) stays in the KF map at count 0 (ReleaseKF 0x00438540), as the loading purge keeps it"
	        : "Route: power attack anim keep (observe) - the deletes of power attack animation files counted; the game's own call");
}

void LogPowerAttackAnimKeepSummary() {
	if (!g_installed || g_log == nullptr) {
		return;
	}
	AcquireSRWLockExclusive(&g_lock);
	const pak::Counts c = g_counts;
	ReleaseSRWLockExclusive(&g_lock);
	char line[600];
	pak::FormatSummary(c, g_mode, line, sizeof(line));
	g_log("%s", line);
}

}  // namespace obng::plugin
