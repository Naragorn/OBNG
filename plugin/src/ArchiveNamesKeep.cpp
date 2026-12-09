#include "ArchiveNamesKeep.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "engine/io/ArchiveNamesKeepLogic.h"

namespace obng::plugin {

namespace {

namespace ank = obng::engine::io::archive_names_keep;

// Read 2026-12-09 in Oblivion.exe 1.2.416 (objdump; tes4decomp Archive.cpp:1078):
//   ArchiveManager::CleanupArchiveStringsAfterStartup 0x0042C970, no arguments: push ecx; mov eax,[0x00B338E0] (six
//     bytes) - the archive list, nodes of {archive, next}; for each archive it reads [0x00B04438] (the directory
//     names' setting, 0x0042C990) and [0x00B04440] (the file names', 0x0042C9F4) and compares them with 1.
//   An archive's flags byte at +0x194: 0x10 its directory names in memory (cleared at 0x0042C9ED), 0x20 its file
//     names (ARCHIVE_FLAG_HAS_FILE_STRINGS, tes4decomp Archive.h:168).
constexpr UInt32 kCleanup = 0x0042C970;
constexpr UInt8 kCleanupBytes[] = {0x51, 0xA1, 0xE0, 0x38, 0xB3, 0x00};
constexpr UInt32 kArchiveList = 0x00B338E0;
constexpr UInt32 kFileNamesSetting = 0x00B04440;
constexpr UInt32 kArchiveFlags = 0x194;
constexpr UInt8 kHasFileNames = 0x20;

using CleanupFn = void(__cdecl*)();

LogFn g_log = nullptr;
void* g_original = nullptr;

void __cdecl Cleanup() {
	SInt32* setting = reinterpret_cast<SInt32*>(static_cast<std::uintptr_t>(kFileNamesSetting));
	const SInt32 before = *setting;
	*setting = ank::SettingFor(before);
	reinterpret_cast<CleanupFn>(g_original)();
	unsigned archives = 0, kept = 0;
	struct Node {
		UInt8* archive;
		Node* next;
	};
	for (const Node* node = *reinterpret_cast<Node* const*>(static_cast<std::uintptr_t>(kArchiveList)); node != nullptr && archives < 4096; node = node->next) {
		if (node->archive != nullptr) {
			++archives;
			kept += (node->archive[kArchiveFlags] & kHasFileNames) != 0 ? 1 : 0;
		}
	}
	if (g_log != nullptr) {
		g_log("Route: archive names keep - the cleanup after the start ran with iRetainFilenameStringTable %d (Oblivion.ini had %d): %u of %u archives "
		      "keep their file names in memory",
		      static_cast<int>(*setting), static_cast<int>(before), kept, archives);
	}
}

}  // namespace

void InstallArchiveNamesKeep(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	g_log = log;
	if (GetPrivateProfileIntA("Route", "ArchiveNamesKeep", 0, iniPath) != 2) {
		return;
	}
	InstallEntryDetour("ArchiveManager::CleanupArchiveStringsAfterStartup 0x0042C970 (archive names keep)", kCleanup, kCleanupBytes, sizeof(kCleanupBytes),
	                   reinterpret_cast<const void*>(&Cleanup), &g_original, log, DetourRole::Route);
}

}  // namespace obng::plugin
