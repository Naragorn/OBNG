#pragma once

// [Probe] Lighting30ShadowBias (src/engine/render/Lighting30ShadowBiasLogic.h): the program Lighting30Shader draws an
// actor's shadow with gets the depth bias of the game's own shadow programs as it is made, so that what stands close
// before a surface casts its shadow there - an actor's own armour and eyes with the option "Self Shadows". On without a
// key; it does something only with Lighting30Kinds.

#include <cstddef>
#include <cstdint>

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallLighting30ShadowBias(const char* iniPath, LogFn log, bool kindsOn);

// Called with each one-pass pixel program of the shader package before the game makes it (Lighting30Clip.cpp): `code` is
// where its `count` tokens stand in memory.
void GiveGameShadowBias(const char* name, UInt32 code, const std::uint32_t* tokens, std::size_t count);

}  // namespace obng::plugin
