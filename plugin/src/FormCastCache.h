#pragma once
// [Route] FormCastCache=0|1|2|3 (FormCastCacheLogic.h has the reading): FormComponentCollection::InitFormComponentArray
// 0x00466E80 with the 25 dynamic casts of a form kept per vtable. 0 the game's own (nothing patched), 1 the game's
// function counted and timed, 2 the cache fills the collection, 3 the game's function runs and the cache is compared
// with it. One entry detour.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallFormCastCache(const char* iniPath, LogFn log);
void LogFormCastCacheSummary();

}  // namespace obng::plugin
