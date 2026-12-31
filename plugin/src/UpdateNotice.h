#pragma once

// [Updates] CheckForUpdates: once a start, a thread asks GitHub for the latest OBNG release (UpdateFetch.h). When it is
// newer than this build, the game's own message box says so over the main menu, once, and waits for a click: OK, or
// Skip this version, which is kept in OBNG-update-skip.txt beside Oblivion.exe until a later one is out.
// The same thread asks for the news (NewsLogic.h, docs/news.md): each is said once, with OK alone, and kept as seen in
// OBNG-news-seen.txt. One box a start, the update's first.
// The version is plugin/VERSION's (OBNG_VERSION). A beta carries its release's number, so its players are not told
// when that release comes out, only of the one after it.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallUpdateNotice(const char* iniPath, LogFn log);

}  // namespace obng::plugin
