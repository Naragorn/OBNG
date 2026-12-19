#pragma once

// The listing of every file and folder under the game's working folder, made once on a thread of its own and shared
// by the routes that answer the operating system's file questions from it ([Route] LooseFileList, ArchiveLooseCheck;
// src/engine/io/LooseFileListLogic.h).
//
// The thread starts at the game's first file question, not when the plugin loads: Mod Organizer 2's virtual folders
// (usvfs) can reach the process after OBSE's plugins do, and a listing made before them misses every file that only a
// mod's folder holds (measured 2026-12-19: no Data\Fonts in the listing, there 20 ms later; a font not found, the crash
// at 0x00575BA9). The game's FileFinder is made in WinMain, after both.

#include "ShadowTimeInfo.h"
#include "engine/io/LooseFileListLogic.h"

namespace obng::plugin {

// Once by each route that asks the listing, before its first AskLooseListing; starts nothing.
void UseLooseListing(LogFn log);
// For a question of the game's: starts the listing at the first one. Null until it is sealed; then the same listing
// for the process's life, or null for good when the working folder could not be read.
const obng::engine::io::loose_file_list::Listing* AskLooseListing();
// The listing when it is sealed, else null; starts nothing (the summaries).
const obng::engine::io::loose_file_list::Listing* LooseListing();
double LooseListingBuildMs();
unsigned LooseListingTwins();

}  // namespace obng::plugin
