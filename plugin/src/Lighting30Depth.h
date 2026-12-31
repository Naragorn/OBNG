#pragma once

// [Probe] Lighting30DepthReset (src/engine/render/Lighting30DepthLogic.h): ParallaxShader, SkinShader and
// SpeedTreeBranchShader set no depth bias for their own passes and draw with the one left by the pass before. The setup
// slot of each is taken; the bias is put back to 0 before the game's setup runs. With [Probe] Lighting30Kinds only,
// which takes away the passes that did that by the way. Counts how often one was left.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

// kindsOn: whether [Probe] Lighting30Kinds moves anything; without it nothing is installed.
void InstallLighting30Depth(const char* iniPath, LogFn log, bool kindsOn);
void LogLighting30DepthSummary();

}  // namespace obng::plugin
