#pragma once
// [Route] WaterReflectionEvery=n (1 = off): while no water is in the picture (the graphics card counts each water draw's
// pixels), the water's reflection (TESWaterSystem::RenderWaterGroupStencil 0x0049BEF0) is rendered in one frame of n, and at
// once when the camera turned or moved (engine/render/WaterReflectionRestLogic.h). Class C: in the first frames with water again the reflection is up to n - 1 frames
// old. WaterReflectionAlternate=1 switches it by summary window for a measurement. Takes the entries of 0x0049BEF0, of the water
// shader's pipeline step 0x007DCBD0 (the texture's only reader) and of its step after the draw 0x007DB160.
#include "ShadowTimeInfo.h"

namespace obng::plugin {

// Reads its keys from the INI at iniPath; installs nothing when off.
void InstallWaterReflectionRest(const char* iniPath, LogFn log);
void LogWaterReflectionRestSummary();

}  // namespace obng::plugin
