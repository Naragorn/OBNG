// [Fix] InventoryScriptWalk: see InventoryScriptWalk.h and InventoryScriptWalkLogic.h.
#include "InventoryScriptWalk.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "InventoryScriptWalkLogic.h"
#include "InventoryScriptWalkStub.h"
#include "Memory.h"
#include "Types.h"

namespace obng::plugin {

namespace {

namespace iw = inventory_script_walk;
namespace cf = crash_fix;

// Read 2026-12-07 in Oblivion.exe 1.2.0.416 (InventoryChanges::RunScripts 0x0048E740):
// 0x0048E89B: call Script::Run 0x004FBE00 (thiscall: ecx the script; the temp reference, the locals, the owner, 0;
// ret 10h). The stub is entered as Run was and leaves as Run does.
constexpr UInt32 kSite = 0x0048E89B;
constexpr UInt8 kSiteBytes[] = {0xE8, 0x60, 0xD5, 0x06, 0x00};
constexpr UInt32 kScriptRun = 0x004FBE00;
// The walk around the call, checked so the frame offsets in InventoryScriptWalkLogic.h hold:
// 0x0048E8A0: test al,al; je +5; mov byte [esp+13h],1; mov eax,[esp+28h]; mov eax,[eax] - this, its list.
constexpr UInt32 kAfter = 0x0048E8A0;
constexpr UInt8 kAfterBytes[] = {0x84, 0xC0, 0x74, 0x05, 0xC6, 0x44, 0x24, 0x13, 0x01, 0x8B, 0x44, 0x24, 0x28, 0x8B, 0x00};
// 0x0048E8C4: cmp [esp+14h],ecx; mov [esp+18h],ecx; jne +1Ah; mov eax,[ebp+0] - the stack count, then the stack.
constexpr UInt32 kOuterCompare = 0x0048E8C4;
constexpr UInt8 kOuterCompareBytes[] = {0x39, 0x4C, 0x24, 0x14, 0x89, 0x4C, 0x24, 0x18, 0x75, 0x1A, 0x8B, 0x45, 0x00};
// 0x0048E908: cmp ebx,[esp+24h]; jne; mov ecx,[esp+18h]; cmp [esp+14h],ecx; jne; mov edx,[esp+20h]; mov eax,[edx+4]
// - the extra list count, then the inner node followed.
constexpr UInt32 kInnerCompare = 0x0048E908;
constexpr UInt8 kInnerCompareBytes[] = {0x3B, 0x5C, 0x24, 0x24, 0x75, 0x1D, 0x8B, 0x4C, 0x24, 0x18, 0x39, 0x4C,
                                        0x24, 0x14, 0x75, 0x1D, 0x8B, 0x54, 0x24, 0x20, 0x8B, 0x42, 0x04};
// 0x0048E95C: mov edx,[esp+1Ch]; mov eax,[edx+4] - the outer node followed.
constexpr UInt32 kOuterNext = 0x0048E95C;
constexpr UInt8 kOuterNextBytes[] = {0x8B, 0x54, 0x24, 0x1C, 0x8B, 0x42, 0x04};

using ScriptRunFn = bool(__fastcall*)(void* script, void* edx, UInt32 reference, UInt32 locals, UInt32 owner, UInt32 flag);

cf::Mode g_mode = cf::Mode::kOff;
LogFn g_log = nullptr;
UInt8* g_stub = nullptr;
// The counts: written by whichever thread runs an inventory's scripts (the main thread's script pass, Activate, an
// item transfer); a summary may be a count apart.
iw::Counts g_counts;

UInt32 ReadWord(UInt32 address) { return *reinterpret_cast<const volatile UInt32*>(static_cast<std::uintptr_t>(address)); }

// The stub's callee: Run as the walk would have called it, then the walk's comparisons on the lists as they are.
// `frame`: the walk's esp after the call returns.
bool __cdecl RunAndCheck(void* script, UInt32 item, UInt32 frame) {
	const UInt32 arguments = frame - 0x10;  // what the walk pushed for Run
	const ScriptRunFn run = reinterpret_cast<ScriptRunFn>(static_cast<std::uintptr_t>(kScriptRun));
	const bool result = run(script, nullptr, ReadWord(arguments), ReadWord(arguments + 4), ReadWord(arguments + 8), ReadWord(arguments + 12));
	++g_counts.runs;
	iw::Kept k;
	k.changes = ReadWord(frame + iw::kFrameChanges);
	k.outerNode = ReadWord(frame + iw::kFrameOuterNode);
	k.item = item;
	k.innerNode = ReadWord(frame + iw::kFrameInnerNode);
	k.outerCount = ReadWord(frame + iw::kFrameOuterCount);
	k.innerCount = ReadWord(frame + iw::kFrameInnerCount);
	const iw::Verdict verdict = iw::Check(ReadWord, k);
	const iw::Action action = iw::Decide(g_mode, verdict);
	if (action == iw::Action::kNone) {
		return result;
	}
	if (verdict == iw::Verdict::kTooLong) {
		++g_counts.tooLong;
	} else {
		++g_counts.lost;
	}
	if (action == iw::Action::kRestart) {
		*reinterpret_cast<volatile UInt32*>(static_cast<std::uintptr_t>(frame + iw::kFrameOuterCount)) = iw::kImpossibleCount;
		++g_counts.restarted;
	}
	const std::uint64_t nth = g_counts.lost + g_counts.tooLong;
	if (cf::Logs(nth)) {
		g_log("Fix: inventory script walk - case %llu: after the item script %08X ran on the inventory %08X, %s (stack %08X, nodes %08X / %08X); %s",
		      static_cast<unsigned long long>(nth), static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(script)), k.changes,
		      iw::VerdictName(verdict), k.item, k.outerNode, k.innerNode,
		      action == iw::Action::kRestart ? "the walk starts over from the head" : "left as it is (log only)");
	}
	return result;
}

bool WalkIsTheGames() {
	return Verify(kSite, kSiteBytes, sizeof(kSiteBytes)) && Verify(kAfter, kAfterBytes, sizeof(kAfterBytes)) &&
	       Verify(kOuterCompare, kOuterCompareBytes, sizeof(kOuterCompareBytes)) && Verify(kInnerCompare, kInnerCompareBytes, sizeof(kInnerCompareBytes)) &&
	       Verify(kOuterNext, kOuterNextBytes, sizeof(kOuterNextBytes));
}

}  // namespace

void InstallInventoryScriptWalk(const char* iniPath, LogFn log) {
	const cf::Mode mode =
	    iniPath != nullptr ? cf::ModeFromIni(static_cast<int>(GetPrivateProfileIntA("Fix", "InventoryScriptWalk", 0, iniPath))) : cf::Mode::kOff;
	if (mode == cf::Mode::kOff || g_mode != cf::Mode::kOff) {
		return;
	}
	if (!WalkIsTheGames()) {
		char have[32];
		DescribeBytes(kSite, have, sizeof(have));
		log("Fix: inventory script walk - the walk at 0x0048E89B is not the game's own bytes (the call reads %s); off", have);
		return;
	}
	constexpr UInt32 kStubSize = 32;
	g_stub = static_cast<UInt8*>(AllocExecutable(kStubSize));
	if (g_stub == nullptr || BuildInventoryScriptWalkStub(g_stub, kStubSize, static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(g_stub)),
	                                                      static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&RunAndCheck))) == 0) {
		log("Fix: inventory script walk - no room for the stub; off");
		return;
	}
	UInt8 patch[5] = {0xE8, 0, 0, 0, 0};
	const UInt32 rel = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(g_stub)) - (kSite + 5);
	std::memcpy(patch + 1, &rel, sizeof(rel));
	g_log = log;
	g_mode = mode;
	if (!SafeWrite(kSite, patch, sizeof(patch))) {
		g_mode = cf::Mode::kOff;
		log("Fix: inventory script walk - the call at 0x0048E89B could not be patched; off");
		return;
	}
	log("Fix: inventory script walk (%s) - the item scripts' walk %s when a script freed a node or stack it keeps", cf::ModeName(mode),
	    mode == cf::Mode::kFix ? "starts over from the head" : "is logged");
}

void LogInventoryScriptWalkSummary() {
	if (g_mode == cf::Mode::kOff || g_log == nullptr) {
		return;
	}
	char line[320];
	iw::FormatSummary(g_counts, g_mode, line, sizeof(line));
	g_log("%s", line);
}

}  // namespace obng::plugin
