// plugin/src/DeletedReferencesLogic.h: which deleted references are hidden, and what brings one back.
#include <cstdio>

#include "DeletedReferencesLogic.h"

using namespace obng::plugin::deleted;

namespace {
int g_failed = 0;
#define CHECK(x) \
	do { \
		if (!(x)) std::printf("FAILED line %d: %s\n", __LINE__, #x), ++g_failed; \
	} while (0)

constexpr Record Gone(std::uint32_t form, std::uint32_t tag = kObject) { return {tag, kDeleted | 0x8000, form}; }
constexpr Record Plain(std::uint32_t form, std::uint32_t tag = kObject) { return {tag, 0x8000, form}; }

void ComesWithItsCell() {
	Held held;
	CHECK(held.Decide(Plain(7), Now::Missing, false) == Act::Game);
	CHECK(held.Decide(Gone(7), Now::Missing, true) == Act::Pass);
	CHECK(held.Decide(Plain(8), Now::Missing, false) == Act::Game);
	// each time the cell is loaded, not only the first
	CHECK(held.Decide(Plain(7), Now::Missing, false) == Act::Hidden);
	CHECK(held.Decide(Plain(7), Now::Missing, false) == Act::Hidden);
	CHECK(held.Decide(Gone(7), Now::Missing, false) == Act::Pass);
}

void ExistsAlready() {
	Held held;
	CHECK(held.Decide(Gone(7), Now::There, true) == Act::Hide);
	// put back from its own plugin for a savegame: hidden again
	CHECK(held.Decide(Plain(7), Now::There, false) == Act::Hidden);
	CHECK(held.Decide(Gone(9), Now::Deleted, true) == Act::Game);
	CHECK(held.Decide(Plain(9), Now::There, false) == Act::Game);
}

void TheLastPluginWins() {
	Held held;
	CHECK(held.Decide(Gone(7), Now::Missing, true) == Act::Pass);
	CHECK(held.Decide(Plain(7), Now::Missing, true) == Act::Game);
	CHECK(held.Decide(Plain(7), Now::Missing, false) == Act::Game);
	CHECK(held.Decide(Gone(7), Now::There, true) == Act::Hide);
	CHECK(held.Decide(Gone(7), Now::There, true) == Act::Hide);  // two plugins delete it
	CHECK(held.Decide(Plain(7), Now::There, false) == Act::Hidden);
	CHECK(held.Size() == 1);
}

void Actors() {
	Held held;
	for (const auto tag : {kNpc, kCreature}) {
		CHECK(held.Decide(Gone(7, tag), Now::There, true) == Act::Game);
		CHECK(held.Decide(Plain(7, tag), Now::There, false) == Act::Game);
		CHECK(held.Decide(Gone(8, tag), Now::Missing, true) == Act::Pass);
		CHECK(held.Decide(Plain(8, tag), Now::Missing, false) == Act::Hidden);
	}
}

void OtherRecords() {
	Held held;
	for (const auto tag : {Tag("DIAL"), Tag("CELL"), Tag("LAND"), Tag("GRUP"), 0u}) {
		CHECK(held.Decide(Gone(7, tag), Now::Missing, true) == Act::Game);
		CHECK(held.Decide(Gone(7, tag), Now::There, true) == Act::Game);
	}
	CHECK(held.Decide(Gone(0), Now::Missing, true) == Act::Game);
	CHECK(held.Size() == 0);
	CHECK(kObject == 0x52464552);
}
}  // namespace

int main() {
	ComesWithItsCell();
	ExistsAlready();
	TheLastPluginWins();
	Actors();
	OtherRecords();
	std::printf(g_failed ? "DeletedReferencesLogicTest: %d failed\n" : "DeletedReferencesLogicTest: passed\n", g_failed);
	return g_failed != 0;
}
