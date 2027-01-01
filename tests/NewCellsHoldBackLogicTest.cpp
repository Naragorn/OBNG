// The row of [Route] NewCellsHoldBack (src/engine/world/NewCellsHoldBackLogic.h).
#include "engine/world/NewCellsHoldBackLogic.h"

#include <cstdint>
#include <cstdio>

namespace hb = obng::engine::world::new_cells_hold_back;

namespace {

int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

void AMove() {
	hb::Held held;
	held.Begin();
	Check(held.Size() == 0 && held.Next() == 0, "an empty row gives nothing");
	bool kept = true;
	for (std::uint32_t root = 1; root <= 9; ++root) {
		kept = kept && held.Keep(root * 16);
	}
	Check(kept && held.Size() == 9 && !held.TooMany(), "a move over a corner: nine cells held");
	Check(!held.Keep(48) && held.Size() == 9, "a root is held once");
	bool inOrder = true;
	for (std::uint32_t root = 1; root <= 9; ++root) {
		inOrder = inOrder && held.Next() == root * 16;
	}
	Check(inOrder && held.Next() == 0 && held.Size() == 0, "drawn in the order of their attach, each once");
}

void AWholeGrid() {
	hb::Held held;
	held.Begin();
	std::size_t kept = 0;
	for (std::uint32_t root = 1; root <= 25; ++root) {
		kept += held.Keep(root) ? 1u : 0u;
	}
	Check(kept == hb::kMost && held.TooMany(), "25 new cells are a new grid, not a move");
	while (held.Next() != 0) {
	}
	held.Begin();
	Check(!held.TooMany() && held.Keep(7) && held.Size() == 1, "the next load is counted anew");
}

}  // namespace

int main() {
	AMove();
	AWholeGrid();
	std::printf("%d failures\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
