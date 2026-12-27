#pragma once
// [Route] JoinBodies: the body parts of a creature that share a look as one model (src/engine/io/NifJoin.h has the
// join and what it changes, src/engine/loading/BodyJoinLogic.h the bookkeeping). 0 = the game's way, 1 = made and
// counted, not shown, 2 = on.
//
// The game's loader reads a creature's part files; MeshMerge's load hook hands their bytes over. Right behind them
// the same loader is asked for the look's joined model, a name no file has, and gets what the join made. When the
// creature is put together, each part is still asked for, so the game's counts of who uses a part stay right, but
// the joined model goes on the skeleton in their place.
#include "MeshMerge.h"

namespace obng::plugin {
// What MeshMerge has to hand over; empty while the route is off.
ModelBytesKeeper BodyJoinKeeper(const char* iniPath);
void InstallBodyJoin(const char* iniPath, LogFn log);
void LogBodyJoin();
}  // namespace obng::plugin
