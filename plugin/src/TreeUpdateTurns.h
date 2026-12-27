#pragma once
// [Route] TreeUpdateEvery=n (1 = off): a tree in the camera's frustum gets its update (BSTreeNode::UpdateSelectedDownwardPass
// 0x00563F20: level of detail, node pass) in one frame of n, and at once when it comes into the frustum, when the camera moved
// far or when its leaf test is due (engine/scene/TreeUpdateTurnsLogic.h). Class C: its level of detail follows up to n - 1
// frames late. TreeUpdateAlternate=1 switches it by summary window for a measurement. Takes the entry of 0x00563F20.
#include "ShadowTimeInfo.h"

namespace obng::plugin {

// Reads its keys from the INI at iniPath; installs nothing when off.
void InstallTreeUpdateTurns(const char* iniPath, LogFn log);
void LogTreeUpdateTurnsSummary();

}  // namespace obng::plugin
