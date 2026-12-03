// Every flow of the fade node's extra data lookup without the lock (src/engine/scene/ExtraDataFindLogic.h): the
// key, the comparison, the search over every size and position, the 16-bit count's edges, the summary.

#include <string>
#include <vector>

#include "Check.h"
#include "engine/scene/ExtraDataFindLogic.h"

using namespace obng::engine::scene::extra_data_find;
using namespace obng::test;

namespace {

struct Object {
	std::uint32_t count = 0;  // as stored: 16 bits
	std::vector<std::string> names;
	int nameReads = 0;
	std::uint32_t Count(Handle) { return count; }
	Handle Entry(Handle, std::uint32_t index) { return 0x100 + index; }
	const char* Name(Handle entry) {
		++nameReads;
		return names.at(entry - 0x100).c_str();
	}
};

Object Of(std::vector<std::string> names) {
	Object o;
	o.names = std::move(names);
	o.count = static_cast<std::uint32_t>(o.names.size());
	return o;
}

void TestCompare() {
	Section("The key");
	Check(ModeOf(0) == Mode::Off && ModeOf(1) == Mode::Verify && ModeOf(2) == Mode::On && ModeOf(3) == Mode::Off && ModeOf(-1) == Mode::Off,
	      "1 verifies, 2 is on, anything else off");

	Section("The comparison");
	Check(Compare("MAL", "MAL") == 0 && Compare("", "") == 0, "equal strings: 0");
	Check(Compare("MAL", "MAK") == 1 && Compare("MAL", "MAM") == -1, "the first differing byte decides");
	Check(Compare("MAL", "MA") == 1 && Compare("MA", "MAL") == -1 && Compare("MAL", "MALX") == -1 && Compare("MAL", "") == 1 && Compare("", "MAL") == -1,
	      "a prefix is smaller");
	Check(Compare("MAL", "mal") == -1, "the case counts");
	Check(Compare("MAL", "\xC4") == -1 && Compare("\xC4", "MAL") == 1 && Compare("\x80", "\x7F") == 1, "bytes compare unsigned");
}

void TestFind() {
	Section("The search");
	Object none = Of({});
	Check(Find(none, 1, "MAL") == 0 && none.nameReads == 0, "an empty array: nothing, no name read");
	Object one = Of({"MAL"});
	Check(Find(one, 1, "MAL") == 0x100 && Find(one, 1, "BSX") == 0 && Find(one, 1, "Prn") == 0, "one entry: found, or not from either side");
	Check(Find(one, 1, nullptr) == 0, "a null key: nothing");

	const std::vector<std::string> sorted = {"BSX", "Blood", "MAL", "Prn", "UPB", "Zone", "billboard"};  // strcmp's order
	int found = 0;
	int missed = 0;
	int cases = 0;
	for (std::size_t n = 1; n <= sorted.size(); ++n) {
		Object o = Of(std::vector<std::string>(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(n)));
		for (std::size_t i = 0; i < n; ++i) {
			++cases;
			found += Find(o, 1, sorted[i].c_str()) == 0x100 + i ? 1 : 0;
		}
		for (const char* absent : {"", "A", "BSY", "MA", "MALX", "Q", "V", "a", "zz"}) {
			missed += Find(o, 1, absent) == 0 ? 1 : 0;
		}
	}
	Check(found == cases && cases == 28, "every entry of every array of 1 to 7 names is found at its place");
	Check(missed == 7 * 9, "keys below, between and above find nothing");

	Object seven = Of(sorted);
	seven.nameReads = 0;
	Find(seven, 1, "MAL");
	const int reads = seven.nameReads;
	Check(reads <= 3, "at most three names read among seven (a binary search)");
	seven.nameReads = 0;
	Check(Find(seven, 1, "Prn") == 0x103 && seven.nameReads == 1, "the middle is read first: (0 + 6) >> 1");

	Section("The 16-bit count's edges");
	Object big = Of({"MAL"});
	big.count = 0x8001;  // top = 0x8000 as a signed word: negative
	Check(Find(big, 1, "MAL") == 0 && big.nameReads == 0, "a count above 0x8000 finds nothing, as the original's signed compare");
	Object wrap = Of({"MAL"});
	wrap.count = 0x10000;  // the word stored is 0
	Check(Find(wrap, 1, "MAL") == 0, "only the count's low word is the count");
	Object unsortedPair = Of({"Prn", "MAL"});
	Check(Find(unsortedPair, 1, "MAL") == 0 && Find(unsortedPair, 1, "Prn") == 0x100, "an unsorted array is searched as the original searches it (the middle first, then one side)");
}

void TestSummary() {
	Section("The lock's owner and the summary");
	Check(!HeldBeside(0, 5) && !HeldBeside(5, 5) && HeldBeside(6, 5), "another thread holds the lock when its owner is neither none nor the caller");
	const Counts last{100, 10, 0, 1};
	const Counts now{1100, 60, 2, 4};
	const Counts w = Window(now, last);
	Check(w.calls == 1000 && w.found == 50 && w.mismatches == 2 && w.lockHeldBeside == 3, "a window is the totals' difference");
	char line[300];
	FormatSummary(w, Mode::Verify, 10, line, sizeof(line));
	std::printf("    %s\n", line);
	Check(std::string(line) == "Route: fade node extra data (verify) - 1000 lookups (100 a frame), 50 found; 2 MISMATCHES with the game's own search; another "
	                           "thread held the lock at 3 of them",
	      "verify");
	FormatSummary(w, Mode::On, 10, line, sizeof(line));
	Check(std::string(line) == "Route: fade node extra data (on) - 1000 lookups without the lock (100 a frame), 50 found", "on");
	FormatSummary(Counts{}, Mode::On, 0, line, sizeof(line));
	Check(std::string(line).find("0 lookups without the lock (0 a frame)") != std::string::npos, "no frame divides by nothing");
	char small[16];
	FormatSummary(w, Mode::On, 10, small, sizeof(small));
	Check(std::string(small).size() < sizeof(small), "a small buffer is not overrun");
}

}  // namespace

int main() {
	TestCompare();
	TestFind();
	TestSummary();
	return Failures();
}
