#pragma once

// A plugin that draws with lighting programs of its own in place of the game's. Oblivion Reloaded is the one known
// (read 2026-12-19, Oblivion Reloaded E3 3.6.0mc beside OBNG 0.1.2, a player's report of a picture fault): it loads
// 245 programs from Data\Shaders\OblivionReloaded, the multi-pass path's SLS programs and the one-pass path's SM3
// programs among them, and they are not the game's with another look - its SLS2003.pso reads four interpolators
// more than the game's (TEXCOORD4, 6, 8, 9: its sun shadow maps at s8 .. s10), its SM3000.pso one more (TEXCOORD8)
// and no sun shadow map at all.
//
// Two of OBNG's routes exchange the game's programs and are right only with the game's own:
// - [Route] DrawInstancing draws a group with OBNG's own vertex program, which writes what the game's pixel program
//   reads and nothing more: the replacer's pixel program would read interpolators nobody wrote.
// - [Probe] Lighting30Kinds hands geometry to the one-pass programs: with the replacer those are other programs
//   than its multi-pass ones, so the geometry would lose what only the multi-pass ones do (its sun shadows).
// Both stay off while such a plugin is loaded, with a line in OBNG.log.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

// The replacer's file name when one is loaded in this process, else null. Asked at a route's install and once more
// at its first work in the world: a plugin can be loaded after OBNG.
const char* ShaderReplacerLoaded();

// A route's look while it works: the first call asks and, when a replacer is there, writes one line under the
// route's name; every call answers whether the route is to stand down. `state` is the route's own, -1 at first.
bool ShaderReplacerCameLate(int& state, LogFn log, const char* route);

}  // namespace obng::plugin
