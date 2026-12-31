#pragma once

// The main loop's call of the update step 0x0040D800 at 0x0040F270 (read 2026-11-19), shared: OBNG's per-step work
// registers here and runs on the main thread right before each step (the next frame's start), in the order added. A
// call another plugin has put there is kept and called in the step's place (StepCallLogic.h).

#include "ShadowTimeInfo.h"

namespace obng::plugin {

using StepHook = void (*)();

// Adds a hook; the call site is patched with the first one. False when there is no call at the site or no place left.
bool AddStepHook(StepHook hook, const char* name, LogFn log);

// The one that waits for the next frame's beginning: right behind every update step, before the main loop's top and
// what other plugins measure there. False when there is no call at the site or there is a pacer already.
bool SetStepPacer(StepHook pacer, const char* name, LogFn log);

}  // namespace obng::plugin
