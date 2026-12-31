#include "UpdateNotice.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <string>

#include "Memory.h"
#include "NewsLogic.h"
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
constexpr const char* kSeenFile = "OBNG-news-seen.txt";    // too
constexpr const char* kRunning = OBNG_VERSION;

LogFn g_log = nullptr;
// [Updates] PretendLatest and PretendNews, for a test: with either set nobody is asked.
std::string g_pretendLatest;
std::string g_pretendNews;
// The thread's until g_ready is set, the main thread's after.
std::string g_latest;
news::News g_news;
news::Seen g_seen;
news::Box g_box = news::Box::None;
std::atomic<bool> g_ready{false};
un::Opening g_opening;

std::string ReadFileText(const char* name, std::size_t most) {
	const HANDLE file = CreateFileA(name, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		return {};
	}
	std::string text(most, '\0');
	DWORD read = 0;
	ReadFile(file, text.data(), static_cast<DWORD>(text.size()), &read, nullptr);
	CloseHandle(file);
	text.resize(read);
	return text;
}

std::string ReadLine(const char* name) {
	const std::string text = ReadFileText(name, 31);
	return text.substr(0, text.find_first_of("\r\n"));
}

bool WriteLine(const char* name, const std::string& text) {
	const HANDLE file = CreateFileA(name, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		return false;
	}
	const std::string line = text + "\r\n";
	DWORD written = 0;
	const bool ok = WriteFile(file, line.data(), static_cast<DWORD>(line.size()), &written, nullptr) && written == line.size();
	CloseHandle(file);
	return ok;
}

bool Pretending() { return !g_pretendLatest.empty() || !g_pretendNews.empty(); }

// True when there is a newer release the player has not skipped; g_latest is it then.
bool CheckRelease() {
	const LatestRelease latest = Pretending() ? LatestRelease{g_pretendLatest, "only PretendNews is set"} : FetchLatestRelease();
	if (latest.tag.empty()) {
		g_log("Update check: %s - no notice", latest.problem.c_str());
		return false;
	}
	switch (un::Judge(latest.tag, kRunning, ReadLine(kSkipFile))) {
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
			return true;
	}
	return false;
}

// Fills g_news when there are any, read before or not.
void CheckNews() {
	const NewsFile file = Pretending() ? NewsFile{g_pretendNews.empty() ? "" : ReadFileText(g_pretendNews.c_str(), 32768), {}} : FetchNews();
	if (!file.problem.empty()) {
		g_log("News check: %s", file.problem.c_str());
		return;
	}
	if (news::IsBlank(file.text)) {
		g_log("News check: none");
		return;
	}
	const auto read = news::Parse(file.text);
	if (!read) {
		g_log("News check: %u bytes that are no news (docs/news.md)", static_cast<unsigned>(file.text.size()));
		return;
	}
	g_news = *read;
	g_log("News check: news %u, %s", g_news.number, g_news.number > g_seen.closed ? "not seen yet" : "seen before");
}

DWORD WINAPI Check(void*) {
	g_seen = news::ParseSeen(ReadLine(kSeenFile));
	const bool newer = CheckRelease();
	CheckNews();
	g_box = news::Choose(newer, g_news.number, g_seen);
	g_ready.store(g_box != news::Box::None, std::memory_order_release);
	return 0;
}

int PressedButton() { return reinterpret_cast<PressedButtonFn>(static_cast<std::uintptr_t>(kPressedButton))(); }

// The game calls these two once their box is closed, on the main thread.
void __cdecl UpdateClosed() {
	const int pressed = PressedButton();
	if (pressed != un::kSkipIndex) {
		g_log("Update notice: closed (button %d)", pressed);
		return;
	}
	const bool kept = WriteLine(kSkipFile, un::Text(*un::ParseVersion(g_latest)));
	g_log("Update notice: %s skipped%s", g_latest.c_str(), kept ? "" : " - but the file could not be written, it will be said again");
}

void __cdecl NewsClosed() {
	PressedButton();  // sets the game's result back
	const bool kept = WriteLine(kSeenFile, news::Text({g_news.number, 0}));
	g_log("News: %u closed%s", g_news.number, kept ? "" : " - but the file could not be written, it will be said again");
}

void OpenUpdate(ShowMessageBoxFn show) {
	const std::string text = un::BoxText(*un::ParseVersion(g_latest), *un::ParseVersion(kRunning));
	const bool shown = show(text.c_str(), &UpdateClosed, 0, un::kButtonOk, un::kButtonSkip, static_cast<const char*>(nullptr));
	g_log("Update notice: %s", shown ? "shown over the main menu" : "the game did not open the message box");
	if (shown && g_news.number > g_seen.closed) {
		const bool kept = WriteLine(kSeenFile, news::Text({g_seen.closed, g_news.number}));
		g_log("News: %u waits for the next start%s", g_news.number, kept ? "" : " - but the file could not be written, the update stays ahead of it");
	}
}

void OpenNews(ShowMessageBoxFn show) {
	const bool shown = show(g_news.text.c_str(), &NewsClosed, 0, un::kButtonOk, static_cast<const char*>(nullptr));
	g_log("News: %u %s", g_news.number, shown ? "shown over the main menu" : "not shown, the game did not open the message box");
}

void Step() {
	if (!g_ready.load(std::memory_order_acquire)) {
		return;
	}
	void* const manager = *reinterpret_cast<void* const*>(static_cast<std::uintptr_t>(kInterfaceManager));
	if (manager == nullptr || !g_opening.Step(reinterpret_cast<TopMenuFn>(static_cast<std::uintptr_t>(kTopMenu))(manager))) {
		return;
	}
	g_ready.store(false, std::memory_order_relaxed);  // once a start
	const auto show = reinterpret_cast<ShowMessageBoxFn>(static_cast<std::uintptr_t>(kShowMessageBox));
	if (g_box == news::Box::News) {
		OpenNews(show);
	} else {
		OpenUpdate(show);
	}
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
	char pretended[MAX_PATH] = {};
	GetPrivateProfileStringA("Updates", "PretendLatest", "", pretended, sizeof(pretended), iniPath);
	g_pretendLatest = pretended;
	GetPrivateProfileStringA("Updates", "PretendNews", "", pretended, sizeof(pretended), iniPath);
	g_pretendNews = pretended;
	const HANDLE thread = CreateThread(nullptr, 0, &Check, nullptr, 0, nullptr);
	if (thread == nullptr) {
		log("Update check: no thread - off");
		return;
	}
	CloseHandle(thread);
}

}  // namespace obng::plugin
