#pragma once

#include <initializer_list>

namespace obng::engine::textures {
enum class Owner { Game, Peer, Other };
enum class Peer { Absent, Known, Unknown };
enum class Route { Skip, Direct, Shared };

// A known companion handles the outer call and forwards all original
// power-of-two inputs to the game's import. Never replace its handler.
constexpr Route Select(Owner owner, Peer peer, bool originalThunk, bool originalImport) {
	if (!originalThunk || !originalImport || owner == Owner::Other || peer == Peer::Unknown) return Route::Skip;
	if (peer == Peer::Known) return Route::Shared;
	return owner == Owner::Game ? Route::Direct : Route::Skip;
}
}  // namespace obng::engine::textures
