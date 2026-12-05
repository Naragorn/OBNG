#pragma once

// The grass fade fix ([Fix] GrassFade, GrassFadePatchLogic.h): the game's
// grass vertex shaders replaced, as the game binds them, by twins that fade
// a blade by its distance from the camera.

#include "FixSettings.h"
#include "ShadowTimeInfo.h"

namespace obng::plugin {

// Hooks the game's device on the main thread (CreateVertexShader and
// SetVertexShader in its method table): at once when it is there, else as the
// game's renderer is made, else before the first update step
// (GrassFadeInstallLogic.h). False if none of these could be arranged.
bool InstallGrassFadeFix(const FixSettings& settings, LogFn log);

// Render thread: 0 when the vertex shader bound last is not a twin, else
// the factor the twin puts on the squared distance (2 for the game's reach,
// 1 for the INI's). For the grass probe, which computes what the bound
// shader makes of a blade.
int GrassFadeFixBoundTwin();

}  // namespace obng::plugin
