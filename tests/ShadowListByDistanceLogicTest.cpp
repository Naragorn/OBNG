// Where an actor new on the shadows' list goes (src/engine/render/ShadowListByDistanceLogic.h).

#include <map>
#include <vector>

#include "Check.h"
#include "engine/render/ShadowListByDistanceLogic.h"

using namespace obng::engine::render::shadow_list_by_distance;

namespace {

// Nodes at 0x10, 0x20, ... each with an actor whose handle is its distance.
struct Nodes {
	std::map<std::uint32_t, std::uint32_t> actor, next;
	explicit Nodes(const std::vector<std::uint32_t>& actors) {
		for (std::uint32_t i = 0; i < actors.size(); ++i) {
			actor[0x10 * (i + 1)] = actors[i];
			next[0x10 * (i + 1)] = i + 1 < actors.size() ? 0x10 * (i + 2) : 0;
		}
	}
	std::uint32_t Actor(std::uint32_t node) const { return actor.at(node); }
	std::uint32_t Next(std::uint32_t node) const { return next.at(node); }
};

Place PlaceOf(const std::vector<std::uint32_t>& actors, std::uint32_t added) {
	return PlaceFor(Nodes(actors), 0x10, added, [](std::uint32_t a, std::uint32_t b) { return a < b; });
}

}  // namespace

int main() {
	Section("The INI value picks the mode");
	Check(ModeOf(1) == Mode::Route && ModeOf(2) == Mode::Count && ModeOf(0) == Mode::Off && ModeOf(9) == Mode::Off, "1 route, 2 count, else off");
	Check(Shipped() == 0, "off when OBNG.ini has no key");

	Section("The place by distance");
	Place place = PlaceOf({100, 300, 500}, 200);
	Check(!place.listed && !place.after && place.node == 0x20 && place.rank == 1, "before the first one that is farther off");
	place = PlaceOf({100, 300, 500}, 50);
	Check(!place.after && place.node == 0x10 && place.rank == 0, "the nearest goes first");
	place = PlaceOf({100, 300, 500}, 900);
	Check(place.after && place.node == 0x30 && place.rank == 3, "the farthest goes behind the last");
	place = PlaceOf({0}, 900);
	Check(!place.after && !place.listed && place.node == 0x10 && place.rank == 0, "into an empty list");
	place = PlaceOf({500, 100, 300}, 300);
	Check(place.listed, "one that is on the list already stays where it is, wherever it stands");

	Section("What the game's first place costs");
	Check(TakesAShadow(PlaceOf({100, 300}, 900), 2), "two nearer ones for two shadows: the second loses its own");
	Check(!TakesAShadow(PlaceOf({100, 300}, 900), 3), "a shadow left over: nobody loses one");
	Check(!TakesAShadow(PlaceOf({100, 300}, 50), 2) && !TakesAShadow(PlaceOf({100}, 100), 1) && !TakesAShadow(PlaceOf({100}, 900), 0),
	      "not for the nearest, one already listed, or without shadows");
	return Failures();
}
