// [Fix] RiderBlend (plugin/src/RiderBlendLogic.h): the blend array a multi-target controller is about to free,
// which items of a rebound sequence point into it (the edges, null and foreign pointers, a broken count), what
// each mode does, and the list of rebound sequences.

#include "Check.h"
#include "RiderBlendLogic.h"

#include <cstdint>
#include <map>
#include <string>

namespace rb = obng::plugin::rider_blend;
namespace cf = obng::plugin::crash_fix;

namespace {

struct Memory {
	std::map<std::uint32_t, std::uint32_t> words;
	std::uint32_t operator()(std::uint32_t address) const {
		const auto found = words.find(address);
		return found != words.end() ? found->second : 0;
	}
	void Set(std::uint32_t address, std::uint32_t value) { words[address] = value; }
};

constexpr std::uint32_t kController = 0x800;
constexpr std::uint32_t kInterps = 0x10000;  // 3 blend interpolators: 0x10000, 0x10030, 0x10060; the end 0x10090
constexpr std::uint32_t kSequence = 0x900;
constexpr std::uint32_t kItems = 0x20000;

Memory Rider() {
	Memory m;
	m.Set(kController + rb::kCtlrInterps, kInterps);
	m.Set(kController + rb::kCtlrCount, 0xABCD0003);  // the count is a 16-bit field: only 3 counts
	m.Set(kSequence + rb::kSeqCount, 5);
	m.Set(kSequence + rb::kSeqItems, kItems);
	const std::uint32_t blends[5] = {kInterps, 0x30000, 0, kInterps + 0x60, kInterps + 0x90};
	for (std::uint32_t i = 0; i < 5; ++i) {
		m.Set(kItems + i * rb::kItemSize + rb::kItemBlend, blends[i]);
	}
	return m;
}

}  // namespace

int main() {
	Section("The array the controller frees");
	{
		const Memory m = Rider();
		const rb::Range r = rb::ArrayOf(m, kController);
		Check(r.from == kInterps && r.to == kInterps + 3 * rb::kInterpSize, "three blend interpolators of 0x30 bytes");
		Check(r.Holds(kInterps) && r.Holds(kInterps + 0x8F) && !r.Holds(kInterps + 0x90) && !r.Holds(kInterps - 1), "its edges");
		Memory none;
		Check(rb::ArrayOf(none, kController).Empty(), "no array");
		Memory zero = Rider();
		zero.Set(kController + rb::kCtlrCount, 0xFFFF0000);
		Check(rb::ArrayOf(zero, kController).Empty() && !rb::ArrayOf(zero, kController).Holds(kInterps), "a count of 0: nothing to free");
	}

	Section("The items pointing into it");
	{
		const Memory m = Rider();
		std::uint32_t items[8] = {};
		bool cut = true;
		const std::uint32_t n = rb::Hits(m, kSequence, rb::ArrayOf(m, kController), items, 8, &cut);
		Check(n == 2 && items[0] == 0 && items[1] == 3 && !cut, "the first and the last element; not the null, the foreign, the one past the end");
		Check(rb::Hits(m, kSequence, rb::Range{}, items, 8, &cut) == 0, "an empty array holds nothing");
	}

	Section("More hits than room: all counted, the first kept");
	{
		const Memory m = Rider();
		std::uint32_t items[1] = {};
		bool cut = true;
		Check(rb::Hits(m, kSequence, rb::ArrayOf(m, kController), items, 1, &cut) == 2 && items[0] == 0, "two counted, one kept");
	}

	Section("A sequence without items, or with a broken count");
	{
		Memory m = Rider();
		m.Set(kSequence + rb::kSeqItems, 0);
		std::uint32_t items[8] = {};
		bool cut = true;
		Check(rb::Hits(m, kSequence, rb::ArrayOf(m, kController), items, 8, &cut) == 0 && !cut, "no item array");
		Memory b = Rider();
		b.Set(kSequence + rb::kSeqCount, rb::kMostItems + 1);
		Check(rb::Hits(b, kSequence, rb::ArrayOf(b, kController), items, 8, &cut) == 0 && cut, "a count beyond the most: cut, nothing read");
		Check(rb::Hits(b, 0, rb::ArrayOf(b, kController), items, 8, &cut) == 0 && !cut, "no sequence");
	}

	Section("What each mode does");
	{
		Check(rb::Decide(cf::Mode::kFix, 2) == rb::Action::kUnbind, "fixed: the items unbound");
		Check(rb::Decide(cf::Mode::kLog, 2) == rb::Action::kLog, "log only: the line");
		Check(rb::Decide(cf::Mode::kOff, 2) == rb::Action::kNone, "off: nothing");
		Check(rb::Decide(cf::Mode::kFix, 0) == rb::Action::kNone && rb::Decide(cf::Mode::kLog, 0) == rb::Action::kNone, "no hit: nothing");
	}

	Section("The rebound sequences");
	{
		rb::Sequences s;
		Check(s.Add(0x900) && s.Add(0xA00) && s.Add(0x900) && s.Count() == 2, "two kept, the same one once");
		Check(s.Remove(0x900) && !s.Remove(0x900) && s.Count() == 1, "one destroyed");
		std::uint32_t out[4] = {};
		Check(s.Snapshot(out, 4) == 1 && out[0] == 0xA00, "the other stays");
	}

	Section("The summary line");
	{
		rb::Counts c;
		c.rebinds = 12;
		c.teardowns = 30;
		c.cases = 1;
		c.items = 9;
		c.unbound = 9;
		char line[384];
		rb::FormatSummary(c, cf::Mode::kFix, 4, line, sizeof(line));
		const std::string s(line);
		Check(s.find("rider blend (fixed)") != std::string::npos && s.find("12 rider rebinds, 4 sequences kept") != std::string::npos &&
		          s.find("30 blend arrays freed") != std::string::npos && s.find("1 with items still pointing in (9 items)") != std::string::npos &&
		          s.find("9 unbound") != std::string::npos,
		      "mode and counts");
	}

	return Failures();
}
