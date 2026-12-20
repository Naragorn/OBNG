#include "CombatTrace.h"

#include <windows.h>
#include "CombatActorPort.h"
#include "Memory.h"

namespace obng::plugin {
namespace {
// Slot 12ce4840. TESScriptFunctions.cpp:9115,9799 and command records
// 0x00B0CC48 / 0x00B0CEA0. TESNPC.cpp:1003 and TESCreature.cpp:762,
// vtable slots 0x00A53E88 and 0x00A53300. See combat-events.md.
LogFn logger;
thread_local CombatContext script, command;
void *run, *start, *place, *npc, *creature;

UInt32 Word(UInt32 p) {
	UInt32 value;
	std::memcpy(&value, reinterpret_cast<const void*>(p), sizeof(value));
	return value;
}
UInt32 Form(UInt32 p) { return p ? Word(p + 0x0C) : 0; }

// ScriptRunProbe.cpp, same thiscall and original eight arguments.
using Runner = bool(__thiscall*)(UInt32, UInt32, UInt32, UInt32, UInt32, UInt32, UInt32, UInt32, float);
bool __fastcall Run(UInt32 self, void*, UInt32 sc, UInt32 owner, UInt32 locals, UInt32 container,
                    UInt32 a, UInt32 b, UInt32 c, float seconds) {
	CombatScope scope(script, {Form(sc), Form(owner)});
	return reinterpret_cast<Runner>(run)(self, sc, owner, locals, container, a, b, c, seconds);
}

// TESScript.h:121. PlaceAtMe returns only its final reference in the low word
// of the double (TESScript.cpp:307). Do not infer the other IDs in a batch.
using Execute = bool(__cdecl*)(UInt32, UInt32, UInt32, UInt32, UInt32, UInt32, double*, UInt32);
template<bool Spawn>
bool __cdecl ExecuteCommand(UInt32 params, UInt32 data, UInt32 ref, UInt32 container, UInt32 sc,
                            UInt32 locals, double* result, UInt32 offset) {
	const CombatContext call{Form(sc), Form(ref)};
	CombatScope scope(command, Spawn ? command : call);
	if (!Spawn) logger("CombatStart %08X %08X %08X", call.script, call.owner, script.script);
	const bool ok = reinterpret_cast<Execute>(Spawn ? place : start)(params, data, ref, container, sc, locals, result, offset);
	if (Spawn && ok && PlacedReference(result))
		logger("CombatPlace %08X %08X %08X %08X", PlacedReference(result), call.script, call.owner, script.script);
	return ok;
}

template<bool Npc>
void __fastcall Copy(UInt32 self, void*, UInt32 source) {
	const UInt32 from = Form(source);
	reinterpret_cast<void(__thiscall*)(UInt32, UInt32)>(Npc ? npc : creature)(self, source);
	if (from) logger("CombatCopy %08X %08X %08X", Form(self), from, script.script);
}

void Describe(UInt32 ref) {
	const auto id = ReadClassicActor(ref, Word);
	if ((id.base >> 24) != 0xff) return;
	const auto base = Word(ref + 0x1C);
	const auto type = Word(base + 4) & 255;
	if (type != 0x23 && type != 0x24) return;
	// Actor's TESFullName at +0xA0 (0x00521F31), BSStringT at +4.
	// Also OblivionWalkers Replace.cpp, kFullNameOffset.
	char name[96];
	CombatName(name, reinterpret_cast<const char*>(Word(base + 0xA4)));
	logger("CombatName %08X %08X %02X %s", id.ref, id.base, type, name);
}
}  // namespace

void TraceCombatSeed(UInt32 first, UInt32 second) {
	if (!logger) return;
	logger("CombatContext %08X %08X %08X %08X %08X %08X", Form(first), Form(second), script.script,
	       script.owner, command.script, command.owner);
	Describe(first);
	Describe(second);
}

void InstallCombatTrace(const char* path, LogFn log) {
	if (GetPrivateProfileIntA("Probe", "CombatScripts", 0, path) != 1) return;
	if (GetPrivateProfileIntA("Probe", "ScriptRuns", 0, path)) {
		log("CombatScripts refused: ScriptRuns holds the runner");
		return;
	}
	logger = log;
	constexpr UInt8 a[]{0x6A, 0xFF, 0x68, 0x5B, 0x73, 0x9B, 0x00};
	constexpr UInt8 b[]{0x83, 0xEC, 0x08, 0x8B, 0x4C, 0x24, 0x20};
	constexpr UInt8 c[]{0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0};
	constexpr UInt8 d[]{0x53, 0x8B, 0x5C, 0x24, 0x08};
	const bool r = InstallEntryDetour("Combat script", 0x00517330, a, sizeof(a), (void*)&Run, &run, log);
	const bool s = InstallEntryDetour("Combat start", 0x00514660, b, sizeof(b), (void*)&ExecuteCommand<false>, &start, log);
	const bool p = InstallEntryDetour("Combat place", 0x00514B50, c, sizeof(c), (void*)&ExecuteCommand<true>, &place, log);
	const bool n = InstallEntryDetour("Combat NPC copy", 0x00521ED0, d, sizeof(d), (void*)&Copy<true>, &npc, log);
	const bool k = InstallEntryDetour("Combat creature copy", 0x0051D0D0, d, sizeof(d), (void*)&Copy<false>, &creature, log);
	log("CombatScripts runner=%u start=%u place=%u npc=%u creature=%u", r, s, p, n, k);
}
}  // namespace obng::plugin
