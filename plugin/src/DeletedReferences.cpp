#include "DeletedReferences.h"

#include <windows.h>
#include <atomic>

#include "DeletedReferencesLogic.h"
#include "NativeCachePatch.h"

namespace obng::plugin {
namespace {
using namespace deleted;

// 1.2.0416. TESDataHandler::ConstructObject(TESFile*, bool), __thiscall, ret 8, and three of its four calls: all
// plugins at the start, a cell's temporary references, an object put back for a savegame. The fourth reads
// the savegame's own objects.
constexpr UInt32 kConstruct = 0x0044DCF0, kStartCall = 0x0044F21C, kCellCall = 0x004D14EE, kResetCall = 0x0045BFD7;
// The record's header in TESFile: tag 0x23C, length 0x240, flags 0x244, form id 0x248 (0x0044DD69 to 0x0044DDC6).
constexpr UInt32 kTagAt = 0x23C, kFlagsAt = 0x244, kFormAt = 0x248;
// TESForm::allForms, and its GetAt(id, form*&), __thiscall (0x0044DDA9 to 0x0044DDB6).
constexpr UInt32 kForms = 0x00B0613C, kGetAt = 0x0055E000;
constexpr UInt8 kGetAtStart[] = {0x53, 0x8b, 0x5c, 0x24, 0x08, 0x56, 0x8b, 0xf1, 0x8b, 0x06};
// ExtraDataList::SetEnableStateParent(null) takes the link away; the list is at 0x44 of a reference.
constexpr UInt32 kSetEnableParent = 0x00420280, kExtraAt = 0x44, kFormFlagsAt = 8;
constexpr UInt8 kSetEnableParentStart[] = {0x6a, 0xff, 0x68, 0x9b, 0x30, 0x9c, 0x00, 0x64, 0xa1, 0x00};

using Construct = SInt32(__thiscall*)(void*, UInt8*, UInt32);
using GetAt = bool(__thiscall*)(void*, UInt32, UInt8**);
using SetEnableParent = void(__thiscall*)(void*, void*);

LogFn g_log = nullptr;
int g_mode = 0;
Held g_held;  // written at the start only, by the one thread that reads the plugins
std::atomic<unsigned> g_passed{}, g_hidden{}, g_later{};

UInt32& Word(UInt8* at, UInt32 offset) {
	return *reinterpret_cast<UInt32*>(at + offset);
}

UInt8* FormOf(UInt32 id) {
	UInt8* form = nullptr;
	return reinterpret_cast<GetAt>(kGetAt)(reinterpret_cast<void*>(kForms), id, &form) ? form : nullptr;
}

// Disabled for good: a parent would set the flag anew from its own state (TESObjectREFR::InitItem 0x004DF820).
void Hide(UInt8* form) {
	Word(form, kFormFlagsAt) |= kDisabled;
	reinterpret_cast<SetEnableParent>(kSetEnableParent)(form + kExtraAt, nullptr);
}

template <bool AtStart>
SInt32 __fastcall Hook(void* self, void*, UInt8* file, UInt32 noExisting) {
	const auto original = reinterpret_cast<Construct>(kConstruct);
	const Record record{Word(file, kTagAt), Word(file, kFlagsAt), Word(file, kFormAt)};
	auto now = Now::Missing;
	UInt8* form = nullptr;
	if (AtStart && (record.flags & kDeleted) && record.form && (form = FormOf(record.form)) != nullptr)
		now = Word(form, kFormFlagsAt) & kDeleted ? Now::Deleted : Now::There;
	const auto act = g_held.Decide(record, now, AtStart);
	if (act == Act::Game) return original(self, file, noExisting);
	auto& count = act == Act::Pass ? g_passed : act == Act::Hide ? g_hidden : g_later;
	++count;
	if (g_mode == 1) return original(self, file, noExisting);
	if (act == Act::Pass) return 1;
	if (act == Act::Hide) {
		Hide(form);
		return 1;
	}
	Word(file, kFlagsAt) |= kDisabled;
	const auto result = original(self, file, noExisting);
	Word(file, kFlagsAt) = record.flags;
	if (auto* const made = FormOf(record.form)) Hide(made);
	return result;
}
}  // namespace

void InstallDeletedReferences(const char* iniPath, LogFn log) {
	const auto mode = GetPrivateProfileIntA("Route", "DeletedReferences", 0, iniPath);
	if ((mode != 1 && mode != 2) || g_mode) return;
	g_log = log;
	const native::Call calls[] = {{kStartCall, kConstruct, reinterpret_cast<const void*>(&Hook<true>)},
	                              {kCellCall, kConstruct, reinterpret_cast<const void*>(&Hook<false>)},
	                              {kResetCall, kConstruct, reinterpret_cast<const void*>(&Hook<false>)}};
	if (!Verify(kGetAt, kGetAtStart, sizeof(kGetAtStart)) ||
	    !Verify(kSetEnableParent, kSetEnableParentStart, sizeof(kSetEnableParentStart)) || !native::InstallCalls(calls)) {
		log("DeletedReferences: unknown code, left alone");
		return;
	}
	g_mode = static_cast<int>(mode);
	log("DeletedReferences: %s", mode == 1 ? "counting only" : "on");
}

void LogDeletedReferences() {
	if (!g_mode) return;
	g_log("DeletedReferences: %u objects hidden, %u waiting for their own plugin's record, %u of these hidden since; %u form ids kept",
	      g_hidden.load(), g_passed.load(), g_later.load(), static_cast<unsigned>(g_held.Size()));
}

}  // namespace obng::plugin
