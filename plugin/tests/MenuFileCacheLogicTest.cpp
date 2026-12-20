// [Route] MenuFileCache (plugin/src/MenuFileCacheLogic.h): the mode from the INI, the cache key, the file stamp, what a lookup
// answers (miss, hit, stale), what the store refuses, what GetXML does in each mode and for each lookup, the include scan
// against a model of the game's own per-byte window, what AddIncludeDirectives does in each mode, the check mode's compare,
// the per-file timings of the observe mode, and the summary lines.

#include "Check.h"
#include "MenuFileCache.h"
#include "MenuFileCacheLogic.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace mfc = obng::plugin::menu_file_cache;

namespace {

// The game's scan in 0x00589110, as read: a window of the last eight bytes, a byte above 0x60 lowered by 0x20, compared with
// "<INCLUDE" by __stricmp (case-insensitive; the window's ninth byte is always 0). True when it matches anywhere.
bool OriginalFindsInclude(const std::string& data) {
	char window[10] = {};
	for (std::size_t i = 0; i < data.size(); ++i) {
		for (int j = 0; j < 7; ++j) {
			window[j] = window[j + 1];
		}
		char c = data[i];
		if (c > 0x60) {
			c = static_cast<char>(c - 0x20);
		}
		window[7] = c;
		const char* pattern = "<INCLUDE";
		bool same = true;
		for (int j = 0; j < 8 && same; ++j) {
			char a = window[j];
			char b = pattern[j];
			if (a >= 'a' && a <= 'z') {
				a = static_cast<char>(a - 0x20);
			}
			if (b >= 'a' && b <= 'z') {
				b = static_cast<char>(b - 0x20);
			}
			same = a == b;
		}
		if (same) {
			return true;
		}
	}
	return false;
}

bool Scan(const std::string& data) {
	return mfc::HasInclude(reinterpret_cast<const std::uint8_t*>(data.data()), data.size());
}

mfc::Stamp Loose(std::uint64_t size, std::uint64_t time) {
	return mfc::Stamp{true, size, time};
}

void TestCopy() {
	Section("The two blocks of a cache hit");
	const std::string text("a\0b", 3);
	for (int failAt = 0; failAt <= 2; ++failAt) {
		mfc::Storage storage{};
		char data[4] = {'?', '?', '?', '?'};
		int calls = 0, frees = 0;
		auto alloc = [&](UInt32 size) -> void* {
			++calls;
			Check(size == (calls == 1 ? sizeof(storage) : sizeof(data)), "header then text including its terminator");
			if (calls == failAt) {
				return nullptr;
			}
			return calls == 1 ? static_cast<void*>(&storage) : data;
		};
		auto release = [&](void* ptr) {
			Check(ptr == &storage, "only the unfinished header belongs to the cache");
			++frees;
		};
		const auto* result = mfc::Copy(text, alloc, release);
		if (failAt == 0) {
			Check(result == &storage && calls == 2 && frees == 0, "the game owns both blocks");
			Check(storage.size == 3 && storage.bytes == data && std::memcmp(data, "a\0b", 4) == 0, "embedded zero preserved, terminator appended");
		} else {
			Check(result == nullptr && calls == failAt && frees == failAt - 1, "fall back to the game without leaking either block");
		}
	}
}

void TestReadResults() {
	Section("The game's answer after a cache lookup");
	mfc::Cache cache;
	const auto stamp = Loose(5, 1);
	const auto& counts = cache.Totals();
	const mfc::Entry* entry = nullptr;
	char data[] = "abc";
	mfc::Storage good{3, data}, noBytes{37, nullptr}, empty{0, data};
	const auto read = [&](const mfc::Storage* result, bool checkHit) {
		return cache.NoteRead("a", stamp, mfc::TextOf(result), mfc::SizeOf(result), checkHit);
	};
	for (const mfc::Storage* absent : {static_cast<mfc::Storage*>(nullptr), &noBytes}) {
		Check(mfc::SizeOf(absent) == 0, "missing header or data has no readable bytes");
		Check(read(absent, false) == mfc::Difference::kNone && counts.entries == 0, "failed miss has no prediction to check");
		Check(read(&good, false) == mfc::Difference::kNone && cache.Equals("a", "abc", 3), "successful miss is kept");
		Check(read(absent, true) == mfc::Difference::kMissing && counts.entries == 0 && counts.bytes == 0, "failed hit reports and drops the stale prediction");
		Check(cache.Find("a", stamp, &entry) == mfc::Lookup::kMiss, "next lookup reads again");
	}
	Check(counts.reads == 6 && counts.compared == 2 && counts.mismatches == 2 && counts.refused == 4, "failed hits counted once each");
	read(&good, false);
	Check(read(&good, true) == mfc::Difference::kNone && counts.compared == 3 && counts.mismatches == 2, "same text agrees");
	data[1] = 'x';
	Check(read(&good, true) == mfc::Difference::kChanged && cache.Equals("a", "axc", 3), "changed text refreshes the entry");
	Check(read(&empty, true) == mfc::Difference::kChanged && counts.entries == 0, "empty text differs and cannot be kept");
	Check(read(nullptr, true) == mfc::Difference::kMissing && counts.entries == 0, "entry already removed during the read");
	Check(counts.compared == 6 && counts.mismatches == 5 && counts.bytes == 0, "summary includes every comparison and no lost bytes");
}

void TestCache() {
	Section("The mode from the INI");
	Check(mfc::ModeFromIni(0) == mfc::Mode::kOff && mfc::ModeFromIni(1) == mfc::Mode::kObserve && mfc::ModeFromIni(2) == mfc::Mode::kOn &&
	          mfc::ModeFromIni(3) == mfc::Mode::kCheck,
	      "0 .. 3");
	Check(mfc::ModeFromIni(4) == mfc::Mode::kOff && mfc::ModeFromIni(-3) == mfc::Mode::kOff, "anything else is off");
	Check(std::string(mfc::ModeName(mfc::Mode::kOn)) == "on" && std::string(mfc::ModeName(mfc::Mode::kCheck)) == "check" &&
	          std::string(mfc::ModeName(mfc::Mode::kObserve)) == "observe" && std::string(mfc::ModeName(mfc::Mode::kOff)) == "off",
	      "the names");

	Section("The key: the whole path, lower case, one kind of slash");
	Check(mfc::KeyOf("Data\\Menus\\Dialog\\Alchemy.xml") == "data\\menus\\dialog\\alchemy.xml", "lower case");
	Check(mfc::KeyOf("Data/Menus/dialog/Alchemy.xml") == "data\\menus\\dialog\\alchemy.xml", "a forward slash is a backslash");
	Check(mfc::KeyOf("Data\\Menus\\a.xml") != mfc::KeyOf("Data\\Menus\\Prefabs\\a.xml"), "the same file name in two folders is two keys (the game's own hash keys only the name)");
	Check(mfc::KeyOf(nullptr).empty() && mfc::KeyOf("").empty(), "no path, no key");

	Section("The file stamp");
	Check(mfc::SameStamp(Loose(10, 5), Loose(10, 5)), "equal");
	Check(!mfc::SameStamp(Loose(10, 5), Loose(11, 5)) && !mfc::SameStamp(Loose(10, 5), Loose(10, 6)), "a size or a time changed");
	Check(mfc::SameStamp(mfc::Stamp{}, mfc::Stamp{}), "no loose file both times (the archives do not change in a session)");
	Check(!mfc::SameStamp(mfc::Stamp{}, Loose(10, 5)) && !mfc::SameStamp(Loose(10, 5), mfc::Stamp{}), "a loose file that appeared or vanished");
	Check(mfc::SameStamp(mfc::Stamp{false, 3, 4}, mfc::Stamp{false, 9, 9}), "without a file the numbers mean nothing");

	Section("The cache: miss, store, hit, stale");
	{
		mfc::Cache cache;
		const std::string xml = "<menu>text</menu>";
		const mfc::Entry* e = nullptr;
		Check(cache.Find("a", Loose(1, 1), &e) == mfc::Lookup::kMiss && e == nullptr, "empty: a miss");
		Check(cache.Store("a", xml.data(), static_cast<std::uint32_t>(xml.size()), Loose(1, 1)) == mfc::StoreResult::kStored, "stored");
		Check(cache.Find("a", Loose(1, 1), &e) == mfc::Lookup::kHit && e != nullptr && e->bytes.size() == xml.size() && e->bytes == xml, "a hit with the same bytes");
		Check(cache.Find("b", Loose(1, 1), &e) == mfc::Lookup::kMiss, "another key: a miss");
		Check(cache.Find("a", Loose(2, 1), &e) == mfc::Lookup::kStale && e == nullptr, "the loose file changed: stale");
		Check(cache.Find("a", Loose(2, 1), &e) == mfc::Lookup::kMiss && cache.Totals().entries == 0 && cache.Totals().bytes == 0, "a stale entry is dropped: the next look is a miss, nothing held");
		Check(cache.Store("a", xml.data(), static_cast<std::uint32_t>(xml.size()), Loose(2, 1)) == mfc::StoreResult::kStored &&
		          cache.Find("a", Loose(2, 1), &e) == mfc::Lookup::kHit,
		      "stored again with the new stamp");
		const mfc::Counts& t = cache.Totals();
		Check(t.hits == 2 && t.misses == 3 && t.stale == 1, "counts: 2 hits, 3 misses (one a stale entry's second look is a miss), 1 stale");
	}
	{
		mfc::Cache cache;
		const std::string a = "<a/>";
		const std::string b = "<bb/>";
		cache.Store("k", a.data(), static_cast<std::uint32_t>(a.size()), mfc::Stamp{});
		Check(cache.Store("k", b.data(), static_cast<std::uint32_t>(b.size()), mfc::Stamp{}) == mfc::StoreResult::kStored && cache.Totals().entries == 1 &&
		          cache.Totals().bytes == b.size(),
		      "storing a key again replaces it and the held bytes follow");
		const mfc::Entry* e = nullptr;
		Check(cache.Find("k", mfc::Stamp{}, &e) == mfc::Lookup::kHit && e->bytes == b, "the new bytes");
	}

	Section("Equals: the check mode's compare against the kept bytes, without counting");
	{
		mfc::Cache cache;
		const std::string xml = "<menu/>";
		cache.Store("a", xml.data(), static_cast<std::uint32_t>(xml.size()), Loose(1, 1));
		Check(cache.Equals("a", xml.data(), static_cast<std::uint32_t>(xml.size())), "the same bytes");
		Check(!cache.Equals("a", "<menu//", 7) && !cache.Equals("a", xml.data(), 6) && !cache.Equals("a", nullptr, 7), "other bytes, another size, none");
		Check(!cache.Equals("b", xml.data(), static_cast<std::uint32_t>(xml.size())), "no such key");
		Check(cache.Totals().hits == 0 && cache.Totals().misses == 0, "nothing counted");
	}

	Section("What the store refuses");
	{
		mfc::Cache cache;
		const std::string xml = "<x/>";
		Check(cache.Store("", xml.data(), 4, mfc::Stamp{}) == mfc::StoreResult::kNoKey, "no key");
		Check(cache.Store("a", nullptr, 4, mfc::Stamp{}) == mfc::StoreResult::kNoBytes && cache.Store("a", xml.data(), 0, mfc::Stamp{}) == mfc::StoreResult::kNoBytes,
		      "no bytes");
		std::vector<char> big(mfc::kMaxEntryBytes + 1, 'x');
		Check(cache.Store("big", big.data(), static_cast<std::uint32_t>(big.size()), mfc::Stamp{}) == mfc::StoreResult::kTooBig, "a single file over the limit");
		std::vector<char> ok(mfc::kMaxEntryBytes, 'x');
		std::uint32_t stored = 0;
		mfc::StoreResult last = mfc::StoreResult::kStored;
		for (std::uint32_t i = 0; i < 100 && last == mfc::StoreResult::kStored; ++i) {
			last = cache.Store(std::string("f") + std::to_string(i), ok.data(), static_cast<std::uint32_t>(ok.size()), mfc::Stamp{});
			if (last == mfc::StoreResult::kStored) {
				++stored;
			}
		}
		Check(last == mfc::StoreResult::kBudget && stored == mfc::kBudgetBytes / mfc::kMaxEntryBytes && cache.Totals().bytes <= mfc::kBudgetBytes,
		      "the budget stops the filling: held bytes never pass it");
		Check(cache.Totals().refused == 5, "five refusals counted: no key, no bytes twice, too big, budget");
	}

}

void TestReadDecisions() {
	Section("GetXML: what is done in each mode");
	Check(mfc::DecideRead(mfc::Mode::kOn, false, mfc::Lookup::kHit) == mfc::ReadAction::kServe, "on, hit: serve a copy");
	Check(mfc::DecideRead(mfc::Mode::kOn, false, mfc::Lookup::kMiss) == mfc::ReadAction::kReadAndStore, "on, miss: the game reads, the result is kept");
	Check(mfc::DecideRead(mfc::Mode::kOn, false, mfc::Lookup::kStale) == mfc::ReadAction::kReadAndStore, "on, stale: the game reads, the new result replaces it");
	Check(mfc::DecideRead(mfc::Mode::kCheck, false, mfc::Lookup::kHit) == mfc::ReadAction::kReadAndCompare, "check, hit: the game reads and the result is compared with the kept one");
	Check(mfc::DecideRead(mfc::Mode::kCheck, false, mfc::Lookup::kMiss) == mfc::ReadAction::kReadAndStore, "check, miss: read and keep");
	Check(mfc::DecideRead(mfc::Mode::kCheck, false, mfc::Lookup::kStale) == mfc::ReadAction::kReadAndStore, "check, stale: read and keep");
	Check(mfc::DecideRead(mfc::Mode::kObserve, false, mfc::Lookup::kHit) == mfc::ReadAction::kReadTimed, "observe: always the game's, timed");
	Check(mfc::DecideRead(mfc::Mode::kObserve, false, mfc::Lookup::kMiss) == mfc::ReadAction::kReadTimed, "observe, miss: the same");
	Check(mfc::DecideRead(mfc::Mode::kOff, false, mfc::Lookup::kHit) == mfc::ReadAction::kRead, "off: the game's own");
	Check(mfc::DecideRead(mfc::Mode::kOn, true, mfc::Lookup::kHit) == mfc::ReadAction::kRead && mfc::DecideRead(mfc::Mode::kCheck, true, mfc::Lookup::kMiss) == mfc::ReadAction::kRead &&
	          mfc::DecideRead(mfc::Mode::kObserve, true, mfc::Lookup::kMiss) == mfc::ReadAction::kRead,
	      "asked to add to the game's own hash (abAdd): never touched, in any mode");

	Section("The compare of the check mode");
	{
		const std::string a = "<menu/>";
		Check(mfc::SameBytes(a, a.data(), static_cast<std::uint32_t>(a.size())), "equal bytes");
		Check(!mfc::SameBytes(a, "<menu//", 7), "one byte different");
		Check(!mfc::SameBytes(a, a.data(), 6), "a different size");
		Check(!mfc::SameBytes(a, nullptr, 7), "no bytes");
		Check(mfc::SameBytes(std::string(), "", 0), "two empty ones");
	}

}

void TestIncludes() {
	Section("The include scan against the game's own window");
	{
		const char* cases[] = {"",
		                       "<",
		                       "<INCLUDE",
		                       "<include",
		                       "<InClUdE src=\"x.xml\">",
		                       "text <menu><include src=\"a\"/></menu>",
		                       "<INCLUD",
		                       "INCLUDE",
		                       "<<INCLUDE",
		                       "< INCLUDE",
		                       "<INCLUDX<INCLUDE",
		                       "<INCLUD\n",
		                       "<menu><name>x</name></menu>",
		                       "<!-- <include src=\"commented\"> -->",
		                       "<inc\xFFlude",
		                       "<INCL{DE",
		                       "<iNcLuDe",
		                       "<\xE9nclude",
		                       "xxxxxxx<include",
		                       "<include"};
		bool all = true;
		for (const char* c : cases) {
			const std::string s = c;
			const bool a = Scan(s);
			const bool b = OriginalFindsInclude(s);
			if (a != b) {
				all = false;
				std::printf("    differs on: %s (scan %d, model %d)\n", c, a, b);
			}
		}
		Check(all, "20 hand-made inputs, the same answer as the model");
		Check(Scan("<INCLUDE") && Scan("zz<include") && Scan("<IncludE x") && !Scan("<INCLUD") && !Scan("") && !Scan("INCLUDE"), "spot checks of the answer itself");
		Check(!mfc::HasInclude(nullptr, 5) && !mfc::HasInclude(nullptr, 0), "no bytes: nothing found, no crash");
		std::uint32_t seed = 99;
		const auto next = [&seed]() {
			seed = seed * 1664525u + 1013904223u;
			return seed >> 10;
		};
		const char alphabet[] = "<>/ \n\"=ainclduINCLDUe{[x-!\xE9\xFF";
		int agreed = 0;
		int included = 0;
		bool allRandom = true;
		for (int round = 0; round < 6000; ++round) {
			std::string s;
			const std::uint32_t length = next() % 40;
			for (std::uint32_t i = 0; i < length; ++i) {
				s += alphabet[next() % (sizeof(alphabet) - 1)];
			}
			if (next() % 3 == 0) {
				s.insert(next() % (s.size() + 1), next() % 2 ? "<include" : "<INCLUDE");
			}
			const bool a = Scan(s);
			const bool b = OriginalFindsInclude(s);
			allRandom = allRandom && a == b;
			agreed += a == b;
			included += b;
		}
		Check(allRandom && agreed == 6000 && included > 500, "6000 random inputs from a hostile alphabet, a third of them with an include: the same answer every time");
		std::string big(200000, 'a');
		Check(!Scan(big), "a long text without one");
		big += "<include";
		Check(Scan(big), "and with one at its end");
	}

	Section("AddIncludeDirectives: what is done in each mode");
	Check(mfc::DecideInclude(mfc::Mode::kOn, false) == mfc::IncludeAction::kReturnInput, "on, no include: the input is the answer, the game's scan skipped");
	Check(mfc::DecideInclude(mfc::Mode::kOn, true) == mfc::IncludeAction::kCallOriginal, "on, an include: the game's own function does the work");
	Check(mfc::DecideInclude(mfc::Mode::kCheck, false) == mfc::IncludeAction::kCallAndCompare && mfc::DecideInclude(mfc::Mode::kCheck, true) == mfc::IncludeAction::kCallAndCompare,
	      "check: the game's own runs, the answers are compared");
	Check(mfc::DecideInclude(mfc::Mode::kObserve, false) == mfc::IncludeAction::kCallTimed && mfc::DecideInclude(mfc::Mode::kObserve, true) == mfc::IncludeAction::kCallTimed,
	      "observe: the game's own, timed");
	Check(mfc::DecideInclude(mfc::Mode::kOff, true) == mfc::IncludeAction::kCallOriginal, "off: the game's own");
	Check(mfc::IncludeAgrees(false, false) && mfc::IncludeAgrees(true, true), "no include and the input returned, an include and a new storage returned");
	Check(!mfc::IncludeAgrees(false, true) && !mfc::IncludeAgrees(true, false), "a disagreement either way");

}

void TestSummaries() {
	Section("The observe mode's per-file timings");
	{
		mfc::Observer obs;
		obs.Note(mfc::Kind::kParse, "data\\menus\\a.xml", 5000, 0);
		obs.Note(mfc::Kind::kRead, "data\\menus\\a.xml", 1000, 800);
		obs.Note(mfc::Kind::kInclude, "data\\menus\\a.xml", 2500, 0);
		obs.Note(mfc::Kind::kParse, "data\\menus\\a.xml", 3000, 0);
		obs.Note(mfc::Kind::kRead, "data\\menus\\a.xml", 900, 800);
		obs.Note(mfc::Kind::kParse, "data\\menus\\b.xml", 9000, 0);
		const mfc::Totals t = obs.Sum();
		Check(t.parses == 3 && t.parseTicks == 17000 && t.reads == 2 && t.readTicks == 1900 && t.includes == 1 && t.includeTicks == 2500 && t.bytes == 1600, "the sums by kind");
		Check(obs.Files() == 2, "two files");
		const mfc::FileStats* top = obs.Top(0);
		Check(top != nullptr && std::string(top->key) == "data\\menus\\b.xml" && top->parseTicks == 9000, "the top file by parse time");
		Check(obs.Top(1) != nullptr && std::string(obs.Top(1)->key) == "data\\menus\\a.xml" && obs.Top(1)->parses == 2 && obs.Top(2) == nullptr, "the second, and no third");
		char line[700];
		mfc::FormatObserve(obs, 1000.0, line, sizeof(line));
		const std::string s = line;
		Check(s.find("(observe)") != std::string::npos && s.find("3 parses") != std::string::npos && s.find("17.0 ms") != std::string::npos &&
		          s.find("data\\menus\\b.xml") != std::string::npos,
		      "the line names the totals and the heaviest file");
		obs.Reset();
		Check(obs.Files() == 0 && obs.Sum().parses == 0, "a new window starts empty");
	}
	{
		mfc::Observer obs;
		for (int i = 0; i < mfc::kMaxFiles + 10; ++i) {
			obs.Note(mfc::Kind::kParse, (std::string("f") + std::to_string(i)).c_str(), 1, 0);
		}
		Check(obs.Files() == mfc::kMaxFiles && obs.Sum().parses == static_cast<std::uint64_t>(mfc::kMaxFiles) + 10, "past the table's size the totals still count, the files stop at the limit");
		char line[700];
		mfc::FormatObserve(mfc::Observer{}, 0.0, line, sizeof(line));
		Check(std::string(line).find("0 parses") != std::string::npos, "an empty window without a clock");
	}

	Section("The route's summary line");
	{
		mfc::Counts c;
		c.hits = 90;
		c.misses = 10;
		c.reads = 10;
		c.stale = 2;
		c.refused = 1;
		c.served = 90;
		c.servedBytes = 9000;
		c.compared = 5;
		c.mismatches = 1;
		c.includeSkipped = 70;
		c.includeCalled = 30;
		c.includeDisagreed = 0;
		char line[700];
		mfc::FormatRoute(c, mfc::Mode::kCheck, 2048, 3, line, sizeof(line));
		const std::string s = line;
		Check(s.find("(check)") != std::string::npos && s.find("90 served") != std::string::npos && s.find("10 read") != std::string::npos &&
		          s.find("5 compared, 1 different") != std::string::npos && s.find("70 skipped") != std::string::npos && s.find("3 files") != std::string::npos,
		      "the counts");
	}
}

}  // namespace

int main() {
	TestCache();
	TestReadDecisions();
	TestCopy();
	TestReadResults();
	TestIncludes();
	TestSummaries();
	return Failures();
}
