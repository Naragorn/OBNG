#pragma once

// [Probe] HangWatch=1 (src/engine/diagnostics/HangWatchLogic.h): a thread of OBNG's looks once a second whether the
// main thread's update steps still come; after ten seconds without one it writes, once a stall, the time, every
// thread's instruction pointer with the code addresses on its stack, the holder of each lock made known to it, and the
// counts a load waits for (LoaderCountsLogic.h), these once more a second later, and a line when the game goes on.
// Loading screens are counted apart from freezes; the game's pause behind another window is neither. HangWatchMs=<ms>
// (10000): the ten seconds, for checking the watch itself.

#include <cstddef>

#include "ShadowTimeInfo.h"

namespace obng::plugin {

// [Probe] HitchWatch=<ms> (the same file): a second thread looks every millisecond how long ago the last update step
// began; past <ms> it writes where the main thread stands (its instruction pointer, the code addresses on its stack,
// the known locks' holders) each millisecond until the next step - what a long step waits for or computes, without
// touching the short ones. For measuring runs; 0 (off) for players.
void InstallHangWatch(const char* iniPath, LogFn log);

// A critical section whose holder a dump should name (the engine's by address, OBNG's own). Up to 48; before or
// after the install.
void HangWatchLock(const char* name, const void* criticalSection);

// A code address as "module+offset", the game's own as the plain address; false for a word that is no module's code.
bool DescribeCodeAddress(UInt32 word, char* out, std::size_t size);

}  // namespace obng::plugin
