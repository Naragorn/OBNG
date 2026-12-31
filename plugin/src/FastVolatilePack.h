#pragma once

// The volatile pack's skip in the game (src/engine/render/VolatilePackLogic.h):
// entry detours on NiDX9Renderer::PackSkinnedGeometryBuffer 0x00763130 and the
// dynamic buffer unlock 0x00776D80.
//
//   [Route] VolatilePack=1: a volatile geometry (a named NPC's head) whose
//     positions, normals and nonzero vertex declaration match its last pack, and
//     whose vertex buffers nobody else has written since, is handed to the
//     packer as static for that call - the packer's own early-out returns
//     without touching the record or the buffers. Everything else packs as
//     before (InstallRouteVolatilePack).
//   [Route] VolatilePack=2 also accepts another declaration for the measured
//     single-stream head layout. It checks the original pack and live
//     declaration independently, then rebinds the device declaration. The
//     72-byte shadow stream still requires a pack on every layout change.
//   [Shadow] VolatilePack=1 or 2: the corresponding decision. A pack that would be
//     skipped runs, and what it writes is compared with the record's last
//     pack byte for byte, leaving out the entry the packer does not write
//     (the colour entry of a data without colours); the game gets the
//     original's pack either way (InstallShadowVolatilePack).
//
// A record has buffers of its own only while that pays (VolatilePackCredit.h):
// it starts in the game's ring, packed as the game packs it, moves out after a
// run of packs that would have been skipped, and goes back when too many packs
// have to run - a head Reloaded E3 draws in turn with two layouts stays in the
// ring.
//
// Both take the same entries as [Probe] PackCache; Load installs neither
// beside it, and the shadow wins over the route.

#include "RouteSettings.h"
#include "ShadowTimeInfo.h"
#include "Types.h"

namespace obng::plugin {

UInt32 InstallRouteVolatilePack(const RouteSettings& settings, LogFn log);
UInt32 InstallShadowVolatilePack(const ShadowSettings& settings, LogFn log);
void LogVolatilePackSummary();

// Shared with GeometryPackSkip.cpp. A buffer record (NiGeometryBufferData) whose owner is the unshared group has vertex
// and index buffers that no other record writes; either move releases what it has, so the next pack must write everything.
bool MoveToUnsharedBuffers(UInt32 record);
bool MoveToSharedRing(UInt32 record);  // back to the game's dynamic group
bool IsUnsharedRecord(UInt32 record);
// Called at every unlock of a vertex buffer, before the packed bytes leave the manager's staging block; false when
// neither VolatilePack is installed, which owns that hook.
using UnlockListener = void (*)(UInt32 manager, UInt32 buffer);
bool ListenToUnlocks(UnlockListener listener);

}  // namespace obng::plugin
