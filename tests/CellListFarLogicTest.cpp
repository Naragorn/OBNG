// Tests of CellListFarLogic.h, and of a cell's list walked at changing distances (CellAnimListLogic.h).
#include "engine/scene/CellAnimListLogic.h"
#include "engine/scene/CellListFarLogic.h"

#include <cstdio>
#include <memory>

namespace far_list = obng::engine::scene::cell_list_far;
namespace lists = obng::engine::scene::cell_anim_list;

namespace {

int g_failures = 0;
void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

}  // namespace

int main() {
	using far_list::Coordinates;
	const Coordinates player{-7, 3, true};
	int near = 0, away = 0;
	for (int x = -2; x <= 2; ++x) {
		for (int y = -2; y <= 2; ++y) { ++(far_list::Far({player.x + x, player.y + y, true}, player) ? away : near); }
	}
	Check(near == 9 && away == 16, "of a 5 x 5 grid the player's cell and its eight neighbours are near");
	Check(!far_list::Far({50, 50, false}, player) && !far_list::Far({50, 50, true}, {0, 0, false}), "an interior on either side: near");
	Check(far_list::Far({INT32_MIN, 0, true}, {INT32_MAX, 0, true}), "the ends of the number range do not wrap");
	Check(far_list::EveryFor({0, 0, true}, player, 4, 16) == 16 && far_list::EveryFor(player, player, 4, 16) == 4, "far 16, near 4");
	Check(far_list::EveryFor({0, 0, true}, player, 1, 16) == 1, "the route off for this window: off for far cells too");
	Check(far_list::EveryFor({0, 0, true}, player, 4, 0) == 4 && far_list::EveryFor({0, 0, true}, player, 4, 3) == 4, "no far number, or a smaller one: the near one");
	{
		auto list = std::make_unique<lists::Lists>();
		const lists::Head head{1, 2};
		int walks = 0, longest = 0, since = 0;
		const auto frame = [&](std::uint32_t f, std::uint32_t every) {
			const bool walk = list->Begin(0x100, head, f, every) == lists::Serve::Walk;
			if (walk) { list->End(); }
			since = walk ? 0 : since + 1;
			longest = since > longest ? since : longest;
			walks += walk ? 1 : 0;
			return walk;
		};
		std::uint32_t f = 1000;
		for (; f < 1160; ++f) { frame(f, 16); }
		Check(walks >= 10 && walks <= 11 && longest == 15, "far: walked once in 16 frames");
		walks = longest = since = 0;
		for (; f < 1164; ++f) { frame(f, 4); }
		Check(walks >= 1, "the player comes near: walked within 4 frames");
	}
	std::printf("%d failures\n", g_failures);
	return g_failures;
}
