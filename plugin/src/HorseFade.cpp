// [Fix] HorseFade: see HorseFade.h and HorseFadeLogic.h.
#include "HorseFade.h"

#include <windows.h>

#include <cstdint>

#include "HorseFadeLogic.h"
#include "Memory.h"
#include "ReferenceTeardown.h"
#include "Types.h"

namespace obng::plugin {

namespace {

namespace hf = horse_fade;
namespace cf = crash_fix;

// pHorseAlpha (HorseFadeLogic.h). Two of its readers checked for the address, so a wrong build refuses:
// 0x0065F5CC mov ecx,[0x00B3BB00] (the dismounted horse's fade, which calls through it) and 0x005EE368
// cmp esi,[0x00B3BB00] (Actor::UpdateAlpha's compare).
constexpr UInt32 kHorseAlpha = 0x00B3BB00;
constexpr UInt32 kFadeRead = 0x0065F5CC;
constexpr UInt8 kFadeReadBytes[] = {0x8B, 0x0D, 0x00, 0xBB, 0xB3, 0x00, 0x85, 0xC9};
constexpr UInt32 kAlphaCompare = 0x005EE368;
constexpr UInt8 kAlphaCompareBytes[] = {0x3B, 0x35, 0x00, 0xBB, 0xB3, 0x00};

cf::Mode g_mode = cf::Mode::kOff;
LogFn g_log = nullptr;
volatile LONG64 g_references = 0;
volatile LONG64 g_cases = 0;
volatile LONG64 g_cleared = 0;

volatile LONG* Pointer() { return reinterpret_cast<volatile LONG*>(static_cast<std::uintptr_t>(kHorseAlpha)); }

void Gone(UInt32 reference) {
	InterlockedIncrement64(&g_references);
	const UInt32 now = static_cast<UInt32>(*Pointer());
	const hf::Action action = hf::Decide(g_mode, now, reference);
	if (action == hf::Action::kNone) {
		return;
	}
	const LONG64 nth = InterlockedIncrement64(&g_cases);
	bool cleared = false;
	if (action == hf::Action::kClear) {
		// Only if it still holds this reference: the main thread may have moved it to a new horse meanwhile.
		cleared = static_cast<UInt32>(InterlockedCompareExchange(Pointer(), 0, static_cast<LONG>(reference))) == reference;
		if (cleared) {
			InterlockedIncrement64(&g_cleared);
		}
	}
	if (cf::Logs(static_cast<std::uint64_t>(nth))) {
		g_log("Fix: horse fade - case %lld: the horse %08X destroyed while the fade pointer was on it; %s", static_cast<long long>(nth), reference,
		      action == hf::Action::kLog ? "left as it is (log only)" : cleared ? "cleared" : "it had moved on meanwhile");
	}
}

}  // namespace

void InstallHorseFade(const char* iniPath, LogFn log) {
	const cf::Mode mode = iniPath != nullptr ? cf::ModeFromIni(static_cast<int>(GetPrivateProfileIntA("Fix", "HorseFade", 0, iniPath))) : cf::Mode::kOff;
	if (mode == cf::Mode::kOff || g_mode != cf::Mode::kOff) {
		return;
	}
	if (!Verify(kFadeRead, kFadeReadBytes, sizeof(kFadeReadBytes)) || !Verify(kAlphaCompare, kAlphaCompareBytes, sizeof(kAlphaCompareBytes))) {
		log("Fix: horse fade - the pointer's readers at 0x0065F5CC / 0x005EE368 are not the game's own bytes; off");
		return;
	}
	g_log = log;
	g_mode = mode;
	if (!AddReferenceTeardownHook(&Gone, "the horse fade fix", log)) {
		g_mode = cf::Mode::kOff;
		return;
	}
	log("Fix: horse fade (%s) - the fade pointer 0x00B3BB00 on a destroyed horse is %s", cf::ModeName(mode), mode == cf::Mode::kFix ? "cleared" : "logged");
}

void LogHorseFadeSummary() {
	if (g_mode == cf::Mode::kOff || g_log == nullptr) {
		return;
	}
	hf::Counts c;
	c.references = static_cast<std::uint64_t>(g_references);
	c.cases = static_cast<std::uint64_t>(g_cases);
	c.cleared = static_cast<std::uint64_t>(g_cleared);
	char line[256];
	hf::FormatSummary(c, g_mode, line, sizeof(line));
	g_log("%s", line);
}

}  // namespace obng::plugin
