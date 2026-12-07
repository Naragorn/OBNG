// [Probe] EditorIdKeys: see EditorIdKeys.h and EditorIdKeysLogic.h.
#include "EditorIdKeys.h"

#include <windows.h>

#include <cstdint>

#include "EditorIdKeysLogic.h"
#include "Memory.h"
#include "StepHooks.h"
#include "Types.h"

namespace obng::plugin {

namespace {

namespace ek = editor_id_keys;

// Read 2026-12-07 in Oblivion.exe 1.2.0.416 (EditorIdKeysLogic.h has the rest):
constexpr UInt32 kMap = 0x00B06164;  // TESForm::allFormsByEditorID
// The data load's insert: mov edx,[edi]; mov eax,[edx+0D4h]; mov ecx,edi; call eax (GetFormEditorID) ...
constexpr UInt32 kInsertRead = 0x0044F2B0;
constexpr UInt8 kInsertReadBytes[] = {0x8B, 0x17, 0x8B, 0x82, 0xD4, 0x00, 0x00, 0x00, 0x8B, 0xCF, 0xFF, 0xD0};
// ... push edi; push eax; mov ecx,0x00B06164 (then SetAt).
constexpr UInt32 kInsert = 0x0044F2D2;
constexpr UInt8 kInsertBytes[] = {0x57, 0x50, 0xB9, 0x64, 0x61, 0xB0, 0x00};
constexpr UInt32 kSlotEditorId = 0xD4;
// TESForm::GetFormByNumericID 0x0046B250: cdecl(id) -> form, a lookup in allForms 0x00B0613C (OBVR calls it too).
constexpr UInt32 kFormById = 0x0046B250;
constexpr UInt8 kFormByIdBytes[] = {0x51, 0x8B, 0x4C, 0x24, 0x08, 0x8D, 0x04, 0x24, 0x50, 0x51, 0xB9, 0x3C, 0x61, 0xB0, 0x00};
constexpr UInt32 kFormIdOffset = 0x0C;  // TESForm: +4 the type, +8 the flags, +0x0C the id
// The player 0x00B333C4 and its cell at +0x40 (0x004CB8D7: mov ecx,[0x00B333C4]; GetParentCell 0x006ECC80 is
// mov eax,[ecx+40h]; ret).
constexpr UInt32 kPlayer = 0x00B333C4;
constexpr UInt32 kParentCell = 0x40;
constexpr UInt32 kParentCellRead = 0x006ECC80;
constexpr UInt8 kParentCellReadBytes[] = {0x8B, 0x41, 0x40, 0xC3};
constexpr UInt32 kMostText = 512;

using FormByIdFn = UInt32(__cdecl*)(UInt32 id);
using EditorIdFn = UInt32(__fastcall*)(void* form, void* edx);

LogFn g_log = nullptr;
ek::Schedule* g_schedule = nullptr;
bool g_ran = false;
bool g_hadCell = false;
double g_ticksPerSecond = 1.0;

bool GuardedWord(UInt32 address, UInt32* value) {
	__try {
		*value = *reinterpret_cast<const volatile UInt32*>(static_cast<std::uintptr_t>(address));
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

// The text at `address`, lower-cased ASCII, at most kMostText - 1 bytes; false when it cannot be read.
bool GuardedText(UInt32 address, char* out) {
	__try {
		const volatile char* s = reinterpret_cast<const volatile char*>(static_cast<std::uintptr_t>(address));
		UInt32 i = 0;
		for (; i + 1 < kMostText && s[i] != 0; ++i) {
			const char c = s[i];
			out[i] = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
		}
		out[i] = 0;
		return true;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

UInt32 GuardedEditorId(UInt32 form) {
	__try {
		const UInt32 vtable = *reinterpret_cast<const volatile UInt32*>(static_cast<std::uintptr_t>(form));
		const EditorIdFn get = reinterpret_cast<EditorIdFn>(static_cast<std::uintptr_t>(
		    *reinterpret_cast<const volatile UInt32*>(static_cast<std::uintptr_t>(vtable + kSlotEditorId))));
		return get(reinterpret_cast<void*>(static_cast<std::uintptr_t>(form)), nullptr);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return 0;
	}
}

struct Port {
	UInt32 Read(UInt32 address) const {
		UInt32 v = 0;
		return GuardedWord(address, &v) ? v : 0;
	}
	bool FormId(UInt32 form, UInt32* id) const { return form != 0 && GuardedWord(form + kFormIdOffset, id); }
	UInt32 FormById(UInt32 id) const { return reinterpret_cast<FormByIdFn>(static_cast<std::uintptr_t>(kFormById))(id); }
	UInt32 EditorId(UInt32 form) const { return GuardedEditorId(form); }
	int Text(UInt32 key, UInt32 now) const {
		char a[kMostText];
		char b[kMostText];
		if (key == 0 || !GuardedText(key, a)) {
			return -1;
		}
		if (now == 0 || !GuardedText(now, b)) {
			b[0] = 0;
		}
		for (UInt32 i = 0;; ++i) {
			if (a[i] != b[i]) {
				return 0;
			}
			if (a[i] == 0) {
				return 1;
			}
		}
	}
};

double Seconds() {
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	return static_cast<double>(now.QuadPart) / g_ticksPerSecond;
}

void Step() {
	UInt32 player = 0;
	UInt32 cell = 0;
	const bool hasCell = GuardedWord(kPlayer, &player) && player != 0 && GuardedWord(player + kParentCell, &cell) && cell != 0;
	const char* when = !g_ran ? "the first update (the main menu)" : hasCell && !g_hadCell ? "the first update in a cell (a load)" : "the periodic check";
	const double now = Seconds();
	const bool due = g_schedule->Due(hasCell, now);
	g_hadCell = hasCell;
	if (!due) {
		return;
	}
	g_ran = true;
	const ek::Result r = ek::Walk(Port{}, kMap);
	const double ms = (Seconds() - now) * 1000.0;
	char line[400];
	ek::FormatResult(r, when, ms, line, sizeof(line));
	g_log("%s", line);
	for (UInt32 i = 0; i < r.firstCount; ++i) {
		g_log("Probe: editor ID keys - %s: the form %08X (id %08X)", ek::KeyName(r.first[i].kind), r.first[i].form, r.first[i].formId);
	}
}

}  // namespace

void InstallEditorIdKeys(const char* iniPath, LogFn log) {
	if (iniPath == nullptr || GetPrivateProfileIntA("Probe", "EditorIdKeys", 0, iniPath) == 0 || g_schedule != nullptr) {
		return;
	}
	if (!Verify(kInsertRead, kInsertReadBytes, sizeof(kInsertReadBytes)) || !Verify(kInsert, kInsertBytes, sizeof(kInsertBytes)) ||
	    !Verify(kFormById, kFormByIdBytes, sizeof(kFormByIdBytes)) || !Verify(kParentCellRead, kParentCellReadBytes, sizeof(kParentCellReadBytes))) {
		log("Probe: editor ID keys - the map's insert, the form lookup or the cell read is not the game's own bytes; off");
		return;
	}
	const UInt32 every = GetPrivateProfileIntA("Probe", "EditorIdKeysEvery", 0, iniPath);
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerSecond = static_cast<double>(frequency.QuadPart);
	g_log = log;
	static ek::Schedule schedule(every);
	g_schedule = &schedule;
	if (!AddStepHook(&Step, "the editor ID key probe", log)) {
		g_schedule = nullptr;
		log("Probe: editor ID keys - no step hook; off");
		return;
	}
	log("Probe: editor ID keys - each key of 0x00B06164 against its form, at the main menu, after a load%s", every != 0 ? " and every few seconds" : "");
}

}  // namespace obng::plugin
