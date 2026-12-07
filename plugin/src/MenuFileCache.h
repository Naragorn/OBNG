#pragma once
// [Route] MenuFileCache=0|1|2|3 (MenuFileCacheLogic.h has the reading and the rules): the menu XML's read and strip at every
// open (Menu::GetXML 0x00585220) and the include scan over its text (Tile::AddIncludeDirectives 0x00589110) - the game's own
// (0), the game's, timed per file (1, with Tile::ParseFile 0x0058DBD0 as the open's whole), a cache of the stripped bytes and
// a fast include scan (2), or the game's own with the cache's and the scan's answers compared (3). Entry detours.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallMenuFileCache(const char* iniPath, LogFn log);
void LogMenuFileCacheSummary();

}  // namespace obng::plugin
