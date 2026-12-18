// A test-only xOBSE plugin: asks the main menu's console for "load <save>" so a game without OBVR (whose harness
// lives in OBVR.dll) gets a save loaded with nobody at the mouse. For tools/release/no-obvr-start.sh; never shipped.
//
// The save's name is the first line of Data/OBSE/Plugins/ObngLoadSave.txt; every further line is a console line run
// after the load, the first 25 s after it and one every 6 s (a message box's first button: ClickMenuButton "#4" 1001).
// The plugin runs them through xOBSE's console interface (id 0, RunScriptLine2) from an xOBSE task (id 8) on the
// game's own loop; the load 20 s after the task first ran - the main menu stands by then. What it did goes into
// ObngLoadSave.log in the game's folder. Layouts: xOBSE obse/PluginAPI.h (OBSEInterface,
// OBSEConsoleInterface, OBSETasksInterface), the same OBVR's src/obse replicas use.
#include <windows.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

struct ObseInterface {
	std::uint32_t obseVersion, oblivionVersion, editorVersion, isEditor;
	bool (*RegisterCommand)(void* info);
	void (*SetOpcodeBase)(std::uint32_t opcode);
	void* (*QueryInterface)(std::uint32_t id);
};

struct PluginInfo {
	std::uint32_t infoVersion;
	const char* name;
	std::uint32_t version;
};

struct ConsoleApi {
	std::uint32_t version;
	bool (*RunScriptLine)(const char*);
	bool (*RunScriptLine2)(const char*, void*, bool);
};

struct TasksApi {
	void* (*EnqueueTask)(void (*)());
	void (*RemoveTask)(void*);
	bool (*IsTaskPresent)(void*);
};

constexpr DWORD kAskAfterMs = 20000, kFirstLineAfterMs = 25000, kLineEveryMs = 6000;
constexpr unsigned kLinesMost = 32;

ConsoleApi* g_console = nullptr;
char g_save[96] = "";
char g_lines[kLinesMost][96];
unsigned g_lineCount = 0, g_linesRun = 0;
DWORD g_lineAt = 0;
DWORD g_firstTick = 0, g_askedAt = 0;
unsigned g_asked = 0;
unsigned long long g_ticks = 0;

void Log(const char* format, ...) {
	FILE* file = std::fopen("ObngLoadSave.log", "a");
	if (file == nullptr) {
		return;
	}
	va_list args;
	va_start(args, format);
	std::fprintf(file, "%lu ms: ", static_cast<unsigned long>(GetTickCount()));
	std::vfprintf(file, format, args);
	std::fputc('\n', file);
	va_end(args);
	std::fclose(file);
}

void Ask() {
	char line[128];
	std::snprintf(line, sizeof(line), "load %s", g_save);
	const bool answer = g_console->RunScriptLine2(line, nullptr, true);
	++g_asked;
	g_askedAt = GetTickCount();
	Log("asked the console for \"%s\" (ask %u, the interface answered %d, %llu task ticks so far)", line, g_asked, answer ? 1 : 0, g_ticks);
}

void Tick() {
	++g_ticks;
	const DWORD now = GetTickCount();
	if (g_firstTick == 0) {
		g_firstTick = now;
		Log("the task runs; the load is asked for in %lu s", static_cast<unsigned long>(kAskAfterMs / 1000));
		return;
	}
	if (g_asked == 0 && now - g_firstTick >= kAskAfterMs) {
		Ask();
	} else if (g_asked == 1 && g_linesRun < g_lineCount && now - g_askedAt >= kFirstLineAfterMs && now - g_lineAt >= kLineEveryMs) {
		const bool answer = g_console->RunScriptLine2(g_lines[g_linesRun], nullptr, true);
		Log("ran \"%s\" (line %u of %u, the interface answered %d)", g_lines[g_linesRun], g_linesRun + 1, g_lineCount, answer ? 1 : 0);
		++g_linesRun;
		g_lineAt = now;
	} else if (g_asked > 0 && g_ticks % 3000 == 0) {
		Log("still running, %llu task ticks", g_ticks);
	}
}

void ReadSave() {
	FILE* file = std::fopen("Data\\OBSE\\Plugins\\ObngLoadSave.txt", "r");
	if (file == nullptr) {
		return;
	}
	if (std::fgets(g_save, sizeof(g_save), file) != nullptr) {
		g_save[std::strcspn(g_save, "\r\n")] = '\0';
		while (g_lineCount < kLinesMost && std::fgets(g_lines[g_lineCount], sizeof(g_lines[0]), file) != nullptr) {
			g_lines[g_lineCount][std::strcspn(g_lines[g_lineCount], "\r\n")] = '\0';
			g_lineCount += g_lines[g_lineCount][0] != '\0' ? 1 : 0;
		}
	}
	std::fclose(file);
}

}  // namespace

extern "C" {

__declspec(dllexport) bool OBSEPlugin_Query(const ObseInterface* obse, PluginInfo* info) {
	info->infoVersion = 3;
	info->name = "ObngLoadSave";
	info->version = 1;
	return obse->isEditor == 0;
}

__declspec(dllexport) bool OBSEPlugin_Load(const ObseInterface* obse) {
	std::remove("ObngLoadSave.log");
	ReadSave();
	if (g_save[0] == '\0') {
		Log("no save named in Data\\OBSE\\Plugins\\ObngLoadSave.txt; nothing to do");
		return true;
	}
	if (obse->obseVersion < 22 || obse->QueryInterface == nullptr) {
		Log("no xOBSE 22 interfaces; nothing to do");
		return true;
	}
	g_console = static_cast<ConsoleApi*>(obse->QueryInterface(0));
	const auto tasks = static_cast<TasksApi*>(obse->QueryInterface(8));
	if (g_console == nullptr || g_console->version < 2 || g_console->RunScriptLine2 == nullptr || tasks == nullptr ||
	    tasks->EnqueueTask == nullptr || tasks->EnqueueTask(&Tick) == nullptr) {
		Log("the console or the task interface is missing; nothing to do");
		g_console = nullptr;
		return true;
	}
	Log("loaded; will ask for \"load %s\" and run %u lines after it", g_save, g_lineCount);
	return true;
}

}  // extern "C"
