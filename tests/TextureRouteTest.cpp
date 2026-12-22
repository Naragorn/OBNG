#include "Check.h"
#include "engine/io/TextureRoute.h"

#include <string_view>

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
	// The published DLLs, by length and SHA-256. A build outside this list stays Unknown.
	auto listed = [](unsigned length, std::string_view sha256) {
		for (const auto& build : kCompanions)
			if (build.length == length && sha256 == build.sha256) return true;
		return false;
	};
	Check(listed(718848, "128053d80e989c2e12014a4a40fe962d88f0f4bb1096f8edbfe595aeb480dda3"), "Engine Refinements 1.0.0-beta is known");
	Check(listed(720384, "2f01fdf39f191fc7ec467453eefa3e3049918854df95d8587e3b082b57c0d34f"), "Engine Refinements 1.0.1-beta is known");
	Check(!listed(720384, "128053d80e989c2e12014a4a40fe962d88f0f4bb1096f8edbfe595aeb480dda3"), "length and hash belong to one build");
	return Failures();
}
