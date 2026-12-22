#pragma once

#include <initializer_list>

namespace obng::engine::textures {
enum class Owner { Game, Peer, Other };
enum class Peer { Absent, Known, Unknown };
enum class Route { Skip, Direct, Shared };

// ProtoEngineRefinements.dll as published on Nexus (mods/56849). Only builds
// whose ResampleCache forwards to the game's thunk belong here: read its source
// at the release's tag, then run both plugins together, before adding one.
struct Companion {
	unsigned length;
	const char* sha256;
	const char* version;
};
inline constexpr Companion kCompanions[] = {
    {718848, "128053d80e989c2e12014a4a40fe962d88f0f4bb1096f8edbfe595aeb480dda3", "1.0.0-beta"},
    {720384, "2f01fdf39f191fc7ec467453eefa3e3049918854df95d8587e3b082b57c0d34f", "1.0.1-beta"},
};

// A known companion handles the outer call and forwards all original
// power-of-two inputs to the game's import. Never replace its handler.
constexpr Route Select(Owner owner, Peer peer, bool originalThunk, bool originalImport) {
	if (!originalThunk || !originalImport || owner == Owner::Other || peer == Peer::Unknown) return Route::Skip;
	if (peer == Peer::Known) return Route::Shared;
	return owner == Owner::Game ? Route::Direct : Route::Skip;
}
}  // namespace obng::engine::textures
