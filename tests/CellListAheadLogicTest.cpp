// Tests of CellListAheadLogic.h over a made-up memory that knows only the words the game's walk would read.
#include "engine/scene/CellListAheadLogic.h"

#include <cstdio>
#include <map>
#include <set>

namespace ahead = obng::engine::scene::cell_list_ahead;

namespace {

int g_failures = 0;
void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

struct Memory {
	std::map<std::uint32_t, std::uint32_t> words;
	std::set<std::uint32_t> asked;
	int unknown = 0;
	std::uint32_t custom = 0;
	bool Plain(std::uint32_t r) const { return r != custom; }
	std::uint32_t Read32(std::uint32_t a) {
		const auto w = words.find(a);
		unknown += w == words.end() ? 1 : 0;
		return w == words.end() ? 0 : w->second;
	}
	std::uint32_t Read16(std::uint32_t a) { return Read32(a); }
	void Prefetch(std::uint32_t a) { asked.insert(a); }

	// Place i of the list, its reference at 0x10000 + i * 0x1000.
	std::uint32_t Reference(std::uint32_t i, bool last, std::uint32_t flags, bool node, std::uint32_t children, bool child) {
		const std::uint32_t place = 0x100 + i * 8, r = 0x10000 + i * 0x1000;
		words[place] = r, words[place + 4] = last ? 0 : place + 8;
		words[r + ahead::kRefBase] = r + 0x200, words[r + ahead::kRefFlags] = flags, words[r + ahead::kRefExtraFirst] = r + 0x300;
		words[r + ahead::kRef3D] = node ? r + 0x400 : 0;
		if (node) { words[r + 0x400 + ahead::kNodeChildCount] = children; }
		if (node && children != 0) {
			words[r + 0x400 + ahead::kNodeChildren] = r + 0x600;
			words[r + 0x600] = child ? r + 0x700 : 0;
		}
		return r;
	}
};

}  // namespace

int main() {
	Check(ahead::FullRateAllowed(2, 1) && ahead::FullRateAllowed(1, 0), "the game's own loop allows warming and inspecting");
	Check(!ahead::FullRateAllowed(1, 2) && !ahead::FullRateAllowed(2, 4), "the reduced-rate routes retain their walk");
	Check(!ahead::FullRateAllowed(0, 1) && !ahead::FullRateAllowed(3, 1), "off and unsupported modes leave the loop alone");
	{
		Memory m;
		const std::uint32_t full = m.Reference(0, false, 0, true, 2, true);
		const std::uint32_t disabled = m.Reference(1, false, 1u << 11, true, 2, true);
		const std::uint32_t deleted = m.Reference(2, false, 1u << 5, true, 2, true);
		const std::uint32_t bare = m.Reference(3, false, 0, false, 0, false);
		const std::uint32_t empty = m.Reference(4, false, 0, true, 0, false);
		const std::uint32_t hole = m.Reference(5, true, 0, true, 1, false);
		ahead::Warm(m, 0x100, ahead::For::Animation);
		Check(m.unknown == 0, "only words the game's walk has a reason to read are read");
		Check(m.asked.count(full + 0x204) && m.asked.count(full + 0x400 + 0xB0) && m.asked.count(full + 0x600) && m.asked.count(full + 0x70C),
		      "a reference in use: base form, node, children and the first child's controller are asked for");
		Check(!m.asked.count(disabled + 0x4B0) && !m.asked.count(deleted + 0x4B0), "a disabled or deleted one: not its node");
		Check(m.asked.count(bare) && m.asked.count(empty + 0x4B0) && !m.asked.count(empty + 0x600), "no 3D and no children: the chain ends there");
		Check(m.asked.count(hole + 0x600) && !m.asked.count(0x0C), "an empty first place: no child is asked for");
	}
	{
		Memory m;
		for (std::uint32_t i = 0; i < 40; ++i) { m.Reference(i, i == 39, 0, true, 1, true); }
		m.words[0x100 + 3 * 8] = 0;  // a place without a reference counts as a place
		const auto end = ahead::Warm(m, 0x100, ahead::For::Animation);
		Check(end == 0x100 + 16 * 8, "one block ahead is predicted including holes");
		Check(m.asked.count(0x10000 + 15 * 0x1000 + 0x70C) && !m.asked.count(0x10000 + 16 * 0x1000), "one block, not further");
		Check(!m.asked.count(0) && m.unknown == 0, "a place without a reference is passed over");
	}
	{
		Memory m;
		const std::uint32_t r = m.Reference(0, true, 0, true, 1, true);
		ahead::Warm(m, 0x100, ahead::For::Script);
		Check(m.asked.count(r + 0x204) && m.asked.count(r + 0x300) && !m.asked.count(r + 0x4B0), "for scripts: the base form and the extra data, not the 3D");
		Memory none;
		ahead::Warm(none, 0, ahead::For::Script);
		Check(none.asked.empty() && none.unknown == 0, "the end of the list: nothing");
	}
	{
		Memory m;
		m.custom = m.Reference(0, false, 0, true, 1, true);
		m.words.erase(m.custom + ahead::kRef3D);
		const auto broken = m.Reference(1, false, 0, true, 1, true);
		m.words[broken + 0x400 + ahead::kNodeChildren] = 0;
		const auto normal = m.Reference(2, true, 0, true, 1, true);
		Check(!ahead::Warm(m, 0x100, ahead::For::Animation), "a partial final block has no successor");
		Check(!m.unknown && !m.asked.count(m.custom + 0x4B0), "an override can store its 3D elsewhere");
		Check(!m.asked.count(0) && m.asked.count(normal + 0x70C), "pass a missing child array and warm the next item");
	}
	std::printf("%d failures\n", g_failures);
	return g_failures;
}
