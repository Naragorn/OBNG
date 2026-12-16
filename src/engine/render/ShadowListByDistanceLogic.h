#pragma once
// [Route] ShadowListByDistance: an actor new on the list the shadows are given out from takes its place by
// distance, not the first place - the walk over plain values (the plugin's ShadowListByDistance.cpp).
//
// Read 2026-12-15 (knowledge/actor-shadows.md, "Who gets a shadow"): the actor shadow step 0x004073D0 gives its few
// shadows to the first actors of the process manager's list at +0x60. ProcessLists::SortActorsCloseToPlayer
// 0x0067A230 sorts that list by the distance to the player every three seconds. In between
// InsertActorCloseToPlayer 0x00674820, called from the actors' update at 0x0067812C with the actor and its distance,
// puts an actor that is not on it at the head and never reads the distance. The list is cut to its 20 nearest, so in
// a crowd the ones cut off come back at the head: an actor up to 3000 units off takes a shadow from the one beside
// the player until the next sort, and that shadow fades out and in again. (The fault was found by the viblivion
// project; the instructions here are the evidence.)
//
// Class C: a different choice on purpose - the one the game's own sort makes three seconds later.
// 64-bit clean: nodes and actors as 32-bit handles behind the caller's reads.
#include <cstdint>

namespace obng::engine::render::shadow_list_by_distance {

// What OBNG runs with when OBNG.ini has no key.
constexpr int Shipped() {
	return 0;
}

// 1 places by distance; 2 leaves the game's way and counts what it costs.
enum class Mode { Off, Route, Count };

constexpr Mode ModeOf(int ini) {
	return ini == 1 ? Mode::Route : ini == 2 ? Mode::Count : Mode::Off;
}

struct Place {
	bool listed = false;       // already on the list: nothing to do
	std::uint32_t node = 0;    // the node to put it before, or the last one when `after`
	bool after = false;        // behind `node`: every listed actor is nearer
	std::uint32_t rank = 0;    // its place from the front, 0 the first
};

constexpr std::uint32_t kNodesAtMost = 4096;

// head: the list's first node (inside the manager, its actor 0 when the list is empty). Memory: Actor(node),
// Next(node). Nearer(actor, other): the game's own comparison says the new one is nearer than the listed one.
template <class Memory, class NearerFn>
Place PlaceFor(const Memory& memory, std::uint32_t head, std::uint32_t actor, NearerFn&& nearer) {
	Place place;
	place.node = head;
	std::uint32_t count = 0;
	for (std::uint32_t node = head; node != 0 && count < kNodesAtMost; node = memory.Next(node), ++count) {
		if (memory.Actor(node) == actor) {
			place.listed = true;
			return place;
		}
	}
	std::uint32_t rank = 0;
	for (std::uint32_t node = head; node != 0 && rank < kNodesAtMost; node = memory.Next(node)) {
		const std::uint32_t other = memory.Actor(node);
		if (other == 0) {
			break;
		}
		place.node = node;
		if (nearer(actor, other)) {
			place.rank = rank;
			return place;
		}
		++rank;
	}
	place.after = rank != 0;
	place.rank = rank;
	return place;
}

// The game puts it first: that takes a shadow from a nearer actor when its place by distance is past the shadows
// given out and the list is long enough to hand out all of them.
constexpr bool TakesAShadow(const Place& place, std::uint32_t shadows) {
	return !place.listed && shadows != 0 && place.rank >= shadows;
}

}  // namespace obng::engine::render::shadow_list_by_distance
