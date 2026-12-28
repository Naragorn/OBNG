#pragma once

#include "ShadowTimeInfo.h"
#include "engine/render/GrassPlacementCache.h"

namespace obng::plugin::grass_storage {
using Table = engine::render::grass_cache::Table<>;
void Start(Table& table, const char* iniPath, LogFn log);
void Changed();
}
