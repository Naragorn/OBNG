// Every flow of the cells' animation lists (src/engine/scene/CellAnimListLogic.h).

#include "Check.h"
#include "engine/scene/CellAnimListLogic.h"

#include <memory>

using namespace obng::engine::scene::cell_anim_list;

namespace {
constexpr Head kHead{0x1000, 0x2000};

// A walk that notes `n` references from `base` on.
void Fill(Lists& l, std::uint32_t base, std::uint32_t n, std::uint32_t parent = 0xCE11) {
	for (std::uint32_t i = 0; i < n; ++i) { l.Note(base + i * 0x100, parent, i % 2 == 1); }
	l.End();
}
}  // namespace

int main() {
	Section("Off: the game's loop");
	{
		auto l = std::make_unique<Lists>();
		Check(l->Begin(0x10, kHead, 1, 1) == Serve::Game && l->Begin(0x10, kHead, 1, 0) == Serve::Game, "every 1 or 0");
		Check(l->Begin(0, kHead, 1, 4) == Serve::Game && l->counts.game == 3, "no cell");
	}

	Section("One walk in four frames, the list in between, in the walk's order");
	{
		auto l = std::make_unique<Lists>();
		Check(l->Begin(0x10, kHead, 1, 4) == Serve::Walk && l->counts.first == 1, "unknown: walked");
		Fill(*l, 0x5000, 3);
		int walks = 0;
		for (std::uint32_t f = 2; f < 42; ++f) {
			const Serve s = l->Begin(0x10, kHead, f, 4);
			if (s == Serve::Walk) {
				++walks;
				Check(l->Size() == 0, "a walk starts with an empty list");
				Fill(*l, 0x5000, 3);
				continue;
			}
			Check(s == Serve::List && l->Size() == 3, "the noted ones");
			Check(l->At(0).reference == 0x5000 && l->At(2).reference == 0x5200 && l->At(1).actor && !l->At(0).actor && l->At(0).parent == 0xCE11, "as noted");
		}
		Check(walks == 10 && l->counts.turn == 10, "ten walks in forty frames");
	}

	Section("The cells take turns");
	{
		auto l = std::make_unique<Lists>();
		for (std::uint32_t c = 1; c <= 24; ++c) {
			l->Begin(c * 0x40, kHead, 1, 4);
			l->End();
		}
		for (std::uint32_t f = 2; f < 6; ++f) {
			for (std::uint32_t c = 1; c <= 24; ++c) {
				if (l->Begin(c * 0x40, kHead, f, 4) == Serve::Walk) { l->End(); }
			}
		}
		l->Take();
		for (std::uint32_t f = 6; f < 10; ++f) {
			for (std::uint32_t c = 1; c <= 24; ++c) {
				if (l->Begin(c * 0x40, kHead, f, 4) == Serve::Walk) { l->End(); }
			}
			Check(l->Take().turn == 6, "six of 24 a frame");
		}
	}

	Section("A new head, a move, a pause: walked at once");
	{
		auto l = std::make_unique<Lists>();
		l->Begin(0x10, kHead, 4, 1000);
		Fill(*l, 0x5000, 2);
		Check(l->Begin(0x10, kHead, 5, 1000) == Serve::List, "nothing new");
		Check(l->Begin(0x10, Head{0x3000, 0x2000}, 6, 1000) == Serve::Walk && l->counts.head == 1, "another item in front");
		Fill(*l, 0x5000, 2);
		Check(l->Begin(0x10, Head{0x3000, 0x2008}, 7, 1000) == Serve::Walk && l->counts.head == 2, "the same item, another next place");
		Fill(*l, 0x5000, 2);
		Check(l->Begin(0x10, Head{0x3000, 0x2008}, 8, 1000) == Serve::List, "served");
		l->Moved();
		Check(l->Begin(0x10, Head{0x3000, 0x2008}, 9, 1000) == Serve::Walk && l->counts.moved == 1, "a reference moved");
		Fill(*l, 0x5000, 2);
		Check(l->Begin(0x10, Head{0x3000, 0x2008}, 10, 1000) == Serve::List, "and once only");
		Check(l->Begin(0x10, Head{0x3000, 0x2008}, 10 + 4, 4) == Serve::Walk, "not walked for n frames: walked");
	}

	Section("More than a list holds: the game's loop, tried again on the turn");
	{
		auto l = std::make_unique<Lists>();
		l->Begin(0x10, kHead, 4, 1000);
		Fill(*l, 0x5000, Lists::kRoom + 1);
		Check(l->Begin(0x10, kHead, 5, 1000) == Serve::Game, "left to the game");
		Check(l->Begin(0x10, kHead, 1000, 1000) == Serve::Walk, "its turn");
		Fill(*l, 0x5000, Lists::kRoom);
		Check(l->Begin(0x10, kHead, 1001, 1000) == Serve::List && l->Size() == Lists::kRoom, "just full");
	}

	Section("A destroyed reference is never handed out again");
	{
		auto l = std::make_unique<Lists>();
		l->Begin(0x10, kHead, 4, 1000);
		Fill(*l, 0x5000, 3);
		l->Begin(0x20, kHead, 4, 1000);
		Fill(*l, 0x5100, 1);  // the same reference noted in two cells
		l->Forget(0x5100);
		l->Forget(0x5100);
		l->Forget(0x9000);
		l->Forget(0);
		Check(l->Begin(0x10, kHead, 5, 1000) == Serve::List && l->At(0).reference == 0x5000 && l->At(1).reference == 0 && l->At(2).reference == 0x5200, "gone here");
		Check(l->Begin(0x20, kHead, 5, 1000) == Serve::List && l->At(0).reference == 0, "and there");
		Check(l->Take().forgotten == 2 && l->Take().forgotten == 0, "counted once each");
		// Many rounds: the filter's counts must come back to nothing, or a later one would be missed.
		for (std::uint32_t f = 6; f < 300; ++f) {
			l->Begin(0x10, Head{f, f}, f, 1000);
			Fill(*l, 0x5000 + f * 0x10, 5);
			l->Forget(0x5000 + f * 0x10);
			Check(l->Begin(0x10, Head{f, f}, f, 1000) == Serve::List && l->At(0).reference == 0 && l->At(4).reference != 0, "forgotten in every round");
		}
	}

	Section("More cells than places: the game's loop; a stale place is taken over");
	{
		auto l = std::make_unique<Lists>();
		std::uint32_t walked = 0, game = 0;
		for (std::uint32_t c = 1; c <= 200; ++c) {
			const Serve s = l->Begin(c * 0x140, kHead, 1, 4);
			walked += s == Serve::Walk ? 1u : 0u;
			game += s == Serve::Game ? 1u : 0u;
			l->End();
		}
		Check(walked <= Lists::kCells && walked > Lists::kCells / 2 && walked + game == 200, "as many as there are places");
		Check(l->Begin(0x77777740, kHead, 2 + Lists::kStale, 4) == Serve::Walk, "a stale place serves another cell");
		l->End();
	}

	Section("A cell not seen for long is unknown again");
	{
		auto l = std::make_unique<Lists>();
		l->Begin(0x10, kHead, 1, 100000);
		Fill(*l, 0x5000, 1);
		Check(l->Begin(0x10, kHead, 2 + Lists::kStale, 100000) == Serve::Walk && l->counts.first == 2, "walked");
	}

	Section("A walk broken off: walked again in the next frame");
	{
		auto l = std::make_unique<Lists>();
		const Head head{0x100, 0x200};
		Check(l->Begin(0x5000, head, 1, 4) == Serve::Walk, "the first time");
		l->Note(0x100, 0x5000, false);
		l->Abort();
		Check(l->Size() == 0, "nothing to call");
		Check(l->Begin(0x5000, head, 2, 4) == Serve::Walk, "the next frame walks");
		l->Note(0x100, 0x5000, false);
		l->End();
		int listed = 0;
		for (std::uint32_t f = 3; f < 6; ++f) {
			if (l->Begin(0x5000, head, f, 4) == Serve::List) { ++listed, Check(l->Size() == 1 && l->At(0).reference == 0x100, "noted once"); } else { l->Note(0x100, 0x5000, false), l->End(); }
		}
		Check(listed >= 2, "lists again after a whole walk");
	}
	return Failures();
}
