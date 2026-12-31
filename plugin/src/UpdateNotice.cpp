#include "UpdateNotice.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <string>

#include "Memory.h"
#include "StepHooks.h"
#include "UpdateFetch.h"
#include "UpdateNoticeLogic.h"

namespace obng::plugin {

namespace {

namespace un = update_notice;

// Read 2026-12-22 in Oblivion.exe 1.2.0.416 (objdump), each named alike by xOBSE's GameAPI.cpp and tes4decomp:
// ShowMessageBox (Interface::CreateMessageMenu): cdecl(text, callback, the first button's result, buttons ..., null) ->
// built. The game keeps the text and the labels as copies.
constexpr UInt32 kShowMessageBox = 0x00579C10;
// Its tail, not its entry, which another plugin may have detoured: push ecx; push edx; call 0x005BC8B0; add esp,14h; pop ecx; ret.
constexpr UInt32 kShowTail = 0x00579CB5;
constexpr UInt8 kShowTailBytes[] = {0x51, 0x52, 0xE8, 0xF4, 0x2B, 0x04, 0x00, 0x83, 0xC4, 0x14, 0x59, 0xC3};
// Interface::GetMessageMenuResult: cdecl() -> the pressed button, InterfaceManager +0xB0, which it sets back to -1.
constexpr UInt32 kPressedButton = 0x00578D70;
constexpr UInt8 kPressedButtonBytes[] = {0x53, 0x6A, 0x01, 0x6A, 0x00, 0xE8, 0xE6, 0x93, 0x00, 0x00, 0x8A, 0x98, 0xB0, 0x00, 0x00, 0x00};
// InterfaceManager::GetTopVisibleMenuID (xOBSE, OBVR's GameAddresses.h): thiscall(manager) -> the id, 0 with none.
constexpr UInt32 kTopMenu = 0x0057CF60;
constexpr UInt8 kTopMenuBytes[] = {0x33, 0xC0, 0x8D, 0x91, 0xE0, 0x00, 0x00, 0x00, 0x83, 0x3A, 0x00};
constexpr UInt32 kInterfaceManager = 0x00B3A6E0;

using ShowMessageBoxFn = bool(__cdecl*)(const char* text, void(__cdecl* callback)(), int firstResult, const char* first, ...);
using PressedButtonFn = char(__cdecl*)();
using TopMenuFn = UInt32(__thiscall*)(void* manager);

constexpr const char* kSkipFile = "OBNG-update-skip.txt";  // beside Oblivion.exe, as OBNG.log
constexpr const char* kRunning = OBNG_VERSION;

LogFn g_log = nullptr;
std::string g_latest;  // [Updates] PretendLatest at first; the thread's until g_newer is set, the main thread's after
std::atomic<bool> g_newer{false};
un::Opening g_opening;

std::string ReadSkipped() {
	const HANDLE file = CreateFileA(kSkipFile, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		return {};
	}
	char text[32] = {};
	DWORD read = 0;
	ReadFile(file, text, sizeof(text) - 1, &read, nullptr);
	CloseHandle(file);
	return std::string(text, std::strcspn(text, "\r\n"));
}

bool WriteSkipped(const std::string& version) {
	const HANDLE file = CreateFileA(kSkipFile, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		return false;
	}
	const std::string line = version + "\r\n";
	DWORD written = 0;
	const bool ok = WriteFile(file, line.data(), static_cast<DWORD>(line.size()), &written, nullptr) && written == line.size();
	CloseHandle(file);
	return ok;
}

DWORD WINAPI Check(void*) {
	const LatestRelease latest = g_latest.empty() ? FetchLatestRelease() : LatestRelease{g_latest, "PretendLatest"};
	if (latest.tag.empty()) {
		g_log("Update check: %s - no notice", latest.problem.c_str());
		return 0;
	}
	switch (un::Judge(latest.tag, kRunning, ReadSkipped())) {
		case un::Verdict::Unreadable:
			g_log("Update check: the latest release's tag is not a version - no notice");
			break;
		case un::Verdict::UpToDate:
			g_log("Update check: latest release %s, running %s - up to date", latest.tag.c_str(), kRunning);
			break;
		case un::Verdict::Skipped:
			g_log("Update check: latest release %s, running %s - skipped by the player (%s)", latest.tag.c_str(), kRunning, kSkipFile);
			break;
		case un::Verdict::Newer:
			g_log("Update check: latest release %s, running %s - the main menu will say so", latest.tag.c_str(), kRunning);
			g_latest = latest.tag;
			g_newer.store(true, std::memory_order_release);
			break;
	}
	return 0;
}

// The game calls it once the box is closed, on the main thread.
void __cdecl Closed() {
	const int pressed = reinterpret_cast<PressedButtonFn>(static_cast<std::uintptr_t>(kPressedButton))();
	if (pressed != un::kSkipIndex) {
		g_log("Update notice: closed (button %d)", pressed);
		return;
	}
	const bool kept = WriteSkipped(un::Text(*un::ParseVersion(g_latest)));
	g_log("Update notice: %s skipped%s", g_latest.c_str(), kept ? "" : " - but the file could not be written, it will be said again");
}

void Step() {
	if (!g_newer.load(std::memory_order_acquire)) {
		return;
	}
	void* const manager = *reinterpret_cast<void* const*>(static_cast<std::uintptr_t>(kInterfaceManager));
	if (manager == nullptr || !g_opening.Step(reinterpret_cast<TopMenuFn>(static_cast<std::uintptr_t>(kTopMenu))(manager))) {
		return;
	}
	g_newer.store(false, std::memory_order_relaxed);  // once a start
	const std::string text = un::BoxText(*un::ParseVersion(g_latest), *un::ParseVersion(kRunning));
	const bool shown = reinterpret_cast<ShowMessageBoxFn>(static_cast<std::uintptr_t>(kShowMessageBox))(
	    text.c_str(), &Closed, 0, un::kButtonOk, un::kButtonSkip, static_cast<const char*>(nullptr));
	g_log("Update notice: %s", shown ? "shown over the main menu" : "the game did not open the message box");
}

}  // namespace

void InstallUpdateNotice(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	if (GetPrivateProfileIntA("Updates", "CheckForUpdates", un::OnByDefault(iniPath) ? 1 : 0, iniPath) == 0) {
		log("Update check: off ([Updates] CheckForUpdates)");
		return;
	}
	if (!Verify(kShowTail, kShowTailBytes, sizeof(kShowTailBytes)) || !Verify(kPressedButton, kPressedButtonBytes, sizeof(kPressedButtonBytes)) ||
	    !Verify(kTopMenu, kTopMenuBytes, sizeof(kTopMenuBytes))) {
		log("Update check: the game's message box or menu stack is not its own code - off");
		return;
	}
	g_log = log;
	if (!AddStepHook(&Step, "the update notice", log)) {
		log("Update check: no step hook - off");
		return;
	}
	char pretended[32] = {};
	GetPrivateProfileStringA("Updates", "PretendLatest", "", pretended, sizeof(pretended), iniPath);
	g_latest = pretended;
	const HANDLE thread = CreateThread(nullptr, 0, &Check, nullptr, 0, nullptr);
	if (thread == nullptr) {
		log("Update check: no thread - off");
		return;
	}
	CloseHandle(thread);
}

}  // namespace obng::plugin
