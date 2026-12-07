#pragma once

// The end of every reference, shared: an entry detour on ~TESObjectREFR 0x004E2920 (the destructor every
// TESObjectREFR and every MobileObject passes: its vtable 0x00A46C44 is written only by the constructor at
// 0x004D9AA6 and by this destructor at 0x004E294C, and ~MobileObject calls it at 0x0065A02B). The hooks run after
// the game's destructor - its own clean-up done, the memory not yet freed - in the order added, on the thread that
// destroys the reference. Used by [Fix] TrapListener and [Fix] HorseFade.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

// `reference`: the destroyed reference's address; a hook must not read through it.
using ReferenceTeardownHook = void (*)(UInt32 reference);

// Adds a hook; the detour is made with the first one. False when the entry is not the game's own or the room is full.
bool AddReferenceTeardownHook(ReferenceTeardownHook hook, const char* name, LogFn log);

}  // namespace obng::plugin
