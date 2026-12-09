#pragma once
// [Route] ArchiveNamesKeep: the archives keep their file names in memory after the start (the plugin's
// ArchiveNamesKeep.cpp).
//
// Read 2026-12-09 (tes4decomp Archive.cpp:1078, :1699, :2176; Oblivion.exe 1.2.416):
// ArchiveManager::CleanupArchiveStringsAfterStartup 0x0042C970 walks the archives [0x00B338E0] once after the start
// and frees each one's table of file names unless Archive::CheckRetain(the archive's own wish, the setting
// iRetainFilenameStringTable:Archive [0x00B04440]) says to keep it: with the setting 1 (the default, and what
// Oblivion.ini ships) the archive's own wish counts, which is never (BSArchive::QRetainFileNames returns 0), with
// any other value but 0 the table stays. Without the table Archive::GetFileString 0x0042CC00 reads a name from the
// archive's file, a byte a read - and when the archive keeps no offsets either (its flag bit 5; none of the 40
// archives of the measured list has it) from the table's first name on, past every name before it.
// FileFinder::BuildFileList 0x00431970 asks for a name of every file a pattern matches: an actor's "*.kf" when its
// 3D is made (TESObjectREFR.cpp:6492), a sound folder's variants (AudioManager.cpp:238), a model's.
// Measured ([Probe] HitchWatch from a step's start, the flight round the Imperial City, run
// obng-profile-ic-flight/20261209-141304): the grid's move at 50.0 s stood 12 ms in
// ArchiveManager::AddArchiveToFileList -> Archive::GetFileString -> BSFile::ReadF (a step of 50.6 ms); the step at
// 1.8 s of every flight 12 ms the same way; a sound folder's handle 3 - 4.6 ms ([Probe] SlowCalls).
// The tables of the measured list: 40 archives, 204 188 files, 6.95 MB in all (4.7 MB of them the voices').
//
// What the route does (class A: the game's own other way, chosen by its own setting): before the cleanup runs the
// setting's 1 becomes 2, so every table stays and GetFileString answers from memory.
#include <cstdint>

namespace obng::engine::io::archive_names_keep {

constexpr std::int32_t kArchivesOwnWish = 1;  // the setting's default: the archive's flag decides
constexpr std::int32_t kKeepAlways = 2;

// The game's rule (Archive::CheckRetain): whether a table stays.
constexpr bool Retained(bool archivesOwnWish, std::int32_t setting) {
	return setting == kArchivesOwnWish ? archivesOwnWish : setting != 0;
}

// The setting the cleanup runs with: the default becomes "always"; a value the player set otherwise (0: never; any
// other: always already) is left.
constexpr std::int32_t SettingFor(std::int32_t setting) {
	return setting == kArchivesOwnWish ? kKeepAlways : setting;
}

}  // namespace obng::engine::io::archive_names_keep
