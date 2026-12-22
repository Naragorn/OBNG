#include "Check.h"
#include "engine/io/TextureRoute.h"

int main() {
	using namespace obng::engine::textures;
	Check(Select(Owner::Game, Peer::Absent, true, true) == Route::Direct, "standalone keeps the tested call");
	Check(Select(Owner::Game, Peer::Known, true, true) == Route::Shared, "leave the original call available to the companion");
	Check(Select(Owner::Peer, Peer::Known, true, true) == Route::Shared, "companion claimed the call first");
	for (auto owner : {Owner::Game, Owner::Peer, Owner::Other}) {
		for (auto peer : {Peer::Absent, Peer::Known, Peer::Unknown}) {
			for (bool thunk : {false, true}) {
				for (bool slot : {false, true}) {
					Route result = Select(owner, peer, thunk, slot);
					if (result == Route::Skip) continue;
					Check(owner != Owner::Other && thunk && slot, "neither foreign hooks nor replacement imports are overwritten");
					Check(result == Route::Direct ? (owner == Owner::Game && peer == Peer::Absent) : peer == Peer::Known,
					      "shared path requires tested companion");
				}
			}
		}
	}
	Check(Select(Owner::Game, Peer::Unknown, true, true) == Route::Skip, "unknown companion leaves texture ownership open");
	Check(Select(Owner::Peer, Peer::Absent, true, true) == Route::Skip, "module identity alone is insufficient");
	return Failures();
}
