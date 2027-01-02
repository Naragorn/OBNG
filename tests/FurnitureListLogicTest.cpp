// The lists of [Route] FurnitureList (src/engine/world/FurnitureListLogic.h).
#include "engine/world/FurnitureListLogic.h"

#include <cstdint>
#include <cstdio>
#include <memory>

namespace fl = obng::engine::world::furniture_list;

namespace {

int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

constexpr fl::Head kHead{0x1000, 0x2000}, kOther{0x1010, 0x2000};

void Fill(fl::Lists& lists, std::uint32_t cell, std::uint32_t frame, std::uint32_t count) {
	lists.Begin(cell, kHead, frame);
	for (std::uint32_t i = 1; i <= count; ++i) {
		lists.Note(i * 0x100, cell);
	}
	lists.End();
}

void AWalk() {
	auto lists = std::make_unique<fl::Lists>();
	Check(fl::ModeOf(0) == fl::Mode::Off && fl::ModeOf(1) == fl::Mode::On && fl::ModeOf(2) == fl::Mode::Check && fl::ModeOf(7) == fl::Mode::Off, "modes");
	Check(lists->Find(0xA0, kHead, 5) == nullptr, "a cell never walked");
	Fill(*lists, 0xA0, 5, 3);
	const auto* list = lists->Find(0xA0, kHead, 5);
	Check(list != nullptr && list->count == 3 && list->reference[0] == 0x100 && list->reference[2] == 0x300 && list->parent[1] == 0xA0, "walked: in the order of the walk");
	Check(lists->Find(0xA0, kOther, 5) == nullptr, "another head: to be walked");
	Check(lists->Find(0xA0, kHead, 5 + fl::Lists::kMostAge) != nullptr && lists->Find(0xA0, kHead, 6 + fl::Lists::kMostAge) == nullptr, "too old: to be walked");
	lists->Forget(0x200);
	Check(lists->Find(0xA0, kHead, 5)->reference[1] == 0 && lists->Find(0xA0, kHead, 5)->reference[2] == 0x300, "a destroyed reference is out, the others stay");
	lists->Begin(0xA0, kHead, 9);
	lists->Note(0x900, 0xA0);
	Check(lists->Find(0xA0, kHead, 9) == nullptr, "during a walk there is no list");
	lists->Abort();
	Check(lists->Find(0xA0, kHead, 9) == nullptr, "a walk broken off leaves none");
	Fill(*lists, 0xA0, 10, 1);
	Check(lists->Find(0xA0, kHead, 10)->count == 1, "walked anew: the old notes are gone");
	Fill(*lists, 0xB0, 11, 0);
	Check(lists->Find(0xB0, kHead, 11) != nullptr && lists->Find(0xB0, kHead, 11)->count == 0, "a cell without furniture has an empty list");
	Check(lists->Find(0, kHead, 11) == nullptr, "no cell");
}

void Rooms() {
	auto lists = std::make_unique<fl::Lists>();
	Fill(*lists, 0xA0, 1, fl::Lists::kRoom);
	Check(lists->Find(0xA0, kHead, 1) != nullptr, "a full list");
	Fill(*lists, 0xA0, 2, fl::Lists::kRoom + 1);
	Check(lists->Find(0xA0, kHead, 2) == nullptr, "more than the room: to be walked");
	Fill(*lists, 0xA0, 3, 4);
	Check(lists->Find(0xA0, kHead, 3) != nullptr, "and a list again when it fits");
	std::uint32_t held = 0;
	for (std::uint32_t frame = 10, cell = 1; cell <= 49; ++cell) {
		Fill(*lists, cell * 0x150, frame, 2);
	}
	for (std::uint32_t cell = 1; cell <= 49; ++cell) {
		const auto* list = lists->Find(cell * 0x150, kHead, 10);
		held += list != nullptr && list->count == 2 ? 1u : 0u;
	}
	std::printf("      49 cells of a 7 x 7 grid: %u have a list\n", held);
	Check(held >= 45, "room for a 7 x 7 grid, all but a few at the worst");
	for (std::uint32_t cell = 100; cell < 149; ++cell) {
		Fill(*lists, cell * 0x150, 200, 1);
	}
	held = 0;
	for (std::uint32_t cell = 100; cell < 149; ++cell) {
		held += lists->Find(cell * 0x150, kHead, 200) != nullptr ? 1u : 0u;
	}
	Check(held >= 45, "stale cells' places are taken over");
}

}  // namespace

int main() {
	AWalk();
	Rooms();
	std::printf("%d failures\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
