// [Route] SaveRefIdIndex (plugin/src/SaveRefIdIndexLogic.h): an index of the save's form id array that answers as the game's
// linear walk does - the mode from the INI, the created-id rule, hits and misses, duplicates, growth, every way the index is
// rebuilt (another array, a shorter one, an invalidation, a guard that trips), the refusals, the append plan, a randomized
// comparison against the walk, the tallies and the summary line.

#include "Check.h"
#include "SaveRefIdIndexLogic.h"

#include <cstdint>
#include <string>
#include <vector>

namespace sri = obng::plugin::save_ref_id_index;

namespace {

sri::View ViewOf(const std::vector<std::uint32_t>& v, std::uint32_t array = 1) {
	return sri::View{array, v.empty() ? nullptr : v.data(), static_cast<std::uint32_t>(v.size())};
}

// What the game's walk answers: the first slot holding the id, or the size (where it appends).
std::uint32_t Walk(const std::vector<std::uint32_t>& v, std::uint32_t id) {
	for (std::uint32_t i = 0; i < v.size(); ++i) {
		if (v[i] == id) {
			return i;
		}
	}
	return static_cast<std::uint32_t>(v.size());
}

bool Same(sri::Index& index, const std::vector<std::uint32_t>& v, std::uint32_t id, std::uint32_t array = 1) {
	const sri::Answer a = index.Find(ViewOf(v, array), id);
	return a.status != sri::Status::kRefused && a.slot == Walk(v, id) && (a.status == sri::Status::kHit) == (Walk(v, id) < v.size());
}

}  // namespace

int main() {
	Section("The mode from the INI");
	Check(sri::ModeFromIni(0) == sri::Mode::kOff && sri::ModeFromIni(1) == sri::Mode::kObserve && sri::ModeFromIni(2) == sri::Mode::kOn &&
	          sri::ModeFromIni(3) == sri::Mode::kCheck,
	      "0 .. 3");
	Check(sri::ModeFromIni(4) == sri::Mode::kOff && sri::ModeFromIni(-1) == sri::Mode::kOff, "anything else is off");
	Check(std::string(sri::ModeName(sri::Mode::kCheck)) == "check" && std::string(sri::ModeName(sri::Mode::kOn)) == "on" &&
	          std::string(sri::ModeName(sri::Mode::kObserve)) == "observe" && std::string(sri::ModeName(sri::Mode::kOff)) == "off",
	      "the names");

	Section("The created-id rule (the game's check before the walk, 0x00446B80)");
	Check(!sri::IsCreated(0) && !sri::IsCreated(0x00000001) && !sri::IsCreated(0xFEFFFFFF), "below 0xFF000000 a plugin's id");
	Check(sri::IsCreated(0xFF000000) && sri::IsCreated(0xFF000001) && sri::IsCreated(0xFFFFFFFF), "from 0xFF000000 a created one");

	Section("Hits, misses, duplicates");
	{
		sri::Index index;
		const std::vector<std::uint32_t> empty;
		const sri::Answer a = index.Find(ViewOf(empty), 5);
		Check(a.status == sri::Status::kMiss && a.slot == 0, "an empty array: a miss, the id would go to slot 0");
		const std::vector<std::uint32_t> v = {0, 5, 7};
		const sri::Answer hit = index.Find(ViewOf(v), 5);
		Check(hit.status == sri::Status::kHit && hit.slot == 1, "5 is at slot 1");
		const sri::Answer zero = index.Find(ViewOf(v), 0);
		Check(zero.status == sri::Status::kHit && zero.slot == 0, "the zero the game keeps at slot 0 is found there");
		const sri::Answer miss = index.Find(ViewOf(v), 9);
		Check(miss.status == sri::Status::kMiss && miss.slot == 3, "9 is not there: a miss, the id would go to slot 3 (the size)");
	}
	{
		sri::Index index;
		const std::vector<std::uint32_t> v = {4, 4, 9, 4};
		Check(index.Find(ViewOf(v), 4).slot == 0 && index.Find(ViewOf(v), 9).slot == 2, "a duplicate answers with its first slot, as the walk does");
	}

	Section("Growth: the game appends, the index follows by syncing the tail only");
	{
		sri::Index index;
		std::vector<std::uint32_t> v = {0, 10, 20};
		Check(Same(index, v, 20) && index.Counts().synced == 3 && index.Counts().rebuilds == 1, "the first call builds from the whole array (3 entries)");
		v.push_back(30);
		v.push_back(40);
		Check(Same(index, v, 40) && index.Counts().synced == 5 && index.Counts().rebuilds == 1, "two appended: only they are synced, no rebuild");
		Check(Same(index, v, 30) && index.Counts().synced == 5, "no new entries: nothing synced");
		const sri::Answer miss = index.Find(ViewOf(v), 50);
		Check(miss.status == sri::Status::kMiss && miss.slot == 5, "a miss says where the game appends");
		v.push_back(50);  // the game appends it
		const sri::Answer hit = index.Find(ViewOf(v), 50);
		Check(hit.status == sri::Status::kHit && hit.slot == 5 && index.Counts().rebuilds == 1, "once appended it is a hit at that slot");
	}
	{
		sri::Index index;
		std::vector<std::uint32_t> v = {1, 2, 3};
		v.reserve(1000);  // the same storage
		Check(Same(index, v, 3), "built");
		std::vector<std::uint32_t> moved = v;  // the game's grow copies into a new block: the entries pointer changes, the array object does not
		moved.push_back(4);
		Check(Same(index, moved, 4) && index.Counts().rebuilds == 1, "a new storage block with the same prefix is no reason to rebuild");
	}

	Section("Rebuilds: another array, a shorter one, an invalidation, a tripped guard");
	{
		sri::Index index;
		std::vector<std::uint32_t> v = {1, 2, 3};
		Check(Same(index, v, 2, 1) && index.Counts().rebuilds == 1, "built for array 1");
		std::vector<std::uint32_t> other = {9, 8, 7, 6};
		Check(Same(index, other, 8, 2) && index.Counts().rebuilds == 2, "another array object: rebuilt");
		Check(index.Find(ViewOf(other, 2), 2).status == sri::Status::kMiss, "an id of the old array is not in the new one");
	}
	{
		sri::Index index;
		std::vector<std::uint32_t> v = {1, 2, 3, 4, 5};
		Check(Same(index, v, 5), "built");
		v = {1, 2};  // RemoveAll and refilled shorter
		Check(Same(index, v, 2) && index.Counts().rebuilds == 2, "a shorter array: rebuilt");
		Check(Same(index, v, 5), "5 is gone");
	}
	{
		sri::Index index;
		std::vector<std::uint32_t> v = {1, 2, 3};
		Check(Same(index, v, 3), "built");
		v = {7, 8, 9, 10};  // RemoveAll and refilled longer with other ids, between two calls (a load)
		index.Invalidate();
		Check(Same(index, v, 9) && Same(index, v, 3) && index.Counts().rebuilds == 2, "invalidated by the load: rebuilt although it grew");
	}
	{
		sri::Index index;
		std::vector<std::uint32_t> v = {1, 2, 3};
		Check(Same(index, v, 3), "built");
		v = {5, 2, 3, 4};  // changed without anyone telling the index: the first entry gives it away
		Check(Same(index, v, 5) && Same(index, v, 1) && index.Counts().rebuilds == 2 && index.Counts().guardTrips == 1, "the first entry changed: the guard rebuilds");
	}
	{
		sri::Index index;
		std::vector<std::uint32_t> v = {1, 2, 3};
		Check(Same(index, v, 3), "built");
		v = {1, 2, 6, 4};  // the last synced entry changed
		Check(Same(index, v, 6) && Same(index, v, 3) && index.Counts().rebuilds == 2 && index.Counts().guardTrips == 1, "the last synced entry changed: the guard rebuilds");
	}

	Section("Refusals: the game's walk runs instead");
	{
		sri::Index index;
		const sri::View noStorage{1, nullptr, 3};
		Check(index.Find(noStorage, 5).status == sri::Status::kRefused && index.Counts().refused == 1, "a size without storage");
		const std::vector<std::uint32_t> v = {1};
		const sri::View tooBig{1, v.data(), sri::kMaxEntries + 1};
		Check(index.Find(tooBig, 5).status == sri::Status::kRefused && index.Counts().refused == 2, "an array beyond the limit");
		const sri::View zeroArray{0, v.data(), 1};
		Check(index.Find(zeroArray, 5).status == sri::Status::kRefused && index.Counts().refused == 3, "no array object");
		Check(index.Find(ViewOf(v), 1).status == sri::Status::kHit, "and it works again afterwards");
	}

	Section("The append plan (the game's inlined Add, 0x0045E10E - 0x0045E177)");
	{
		const sri::AppendPlan p = sri::PlanAppend(16, 4, 8, 77);
		Check(!p.grow && p.newSize == 5 && p.counted && p.slot == 4, "room left: no grow, size + 1, counted, the slot is the old size");
		const sri::AppendPlan full = sri::PlanAppend(4, 4, 8, 77);
		Check(full.grow && full.growTo == 12 && full.newSize == 5 && full.slot == 4, "full: grow to size + growBy first");
		const sri::AppendPlan zero = sri::PlanAppend(16, 4, 8, 0);
		Check(!zero.counted && zero.newSize == 5 && zero.slot == 4, "an id of 0 is stored but not counted (the +0x10 count)");
		const sri::AppendPlan over = sri::PlanAppend(2, 5, 3, 1);
		Check(over.grow && over.growTo == 8, "past the capacity (cannot happen, the game would write out of bounds too): grows as the original");
	}

	Section("Randomized: the index answers as the walk does through appends, loads and rebuilds");
	{
		sri::Index index;
		std::vector<std::uint32_t> v = {0};
		std::uint32_t seed = 12345;
		const auto next = [&seed]() {
			seed = seed * 1664525u + 1013904223u;
			return seed >> 8;
		};
		bool all = true;
		std::uint32_t array = 1;
		for (int step = 0; step < 20000 && all; ++step) {
			const std::uint32_t r = next() % 100;
			const std::uint32_t id = (next() % 400) * 0x101;
			if (r < 5) {  // a load: the array is refilled, the hook invalidates
				v.assign(1 + next() % 200, 0);
				for (auto& e : v) {
					e = (next() % 400) * 0x101;
				}
				index.Invalidate();
			} else if (r < 6) {  // a new array object
				++array;
				v = {0};
			} else if (r < 8) {  // RemoveAll and the zero at slot 0 (CleanupMaps), with the hook
				v = {0};
				index.Invalidate();
			}
			const sri::Answer a = index.Find(ViewOf(v, array), id);
			all = all && a.status != sri::Status::kRefused && a.slot == Walk(v, id) && (a.status == sri::Status::kHit) == (Walk(v, id) < v.size());
			if (a.status == sri::Status::kMiss) {
				v.push_back(id);  // the game appends what was not found
			}
		}
		Check(all, "20000 steps: every answer equals the walk's");
		Check(index.Counts().rebuilds > 100 && index.Counts().guardTrips == 0, "the rebuilds came from the hooks and the array changes, no guard had to trip");
	}

	Section("The tallies and the summary line");
	{
		sri::Index index;
		const std::vector<std::uint32_t> v = {0, 10, 20, 30};
		index.Find(ViewOf(v), 20);  // hit at 2: a walk reads 3
		index.Find(ViewOf(v), 99);  // miss: a walk reads 4
		index.Find(ViewOf(v), 0);   // hit at 0: a walk reads 1
		const sri::Counts& c = index.Counts();
		Check(c.calls == 3 && c.hits == 2 && c.misses == 1 && c.walked == 8, "3 calls, 2 hits, a miss; the walk would have read 3 + 4 + 1 entries");
		sri::Counts w = c;
		w.created = 5;
		w.ticks = 3000;
		w.longest = 2000;
		char line[500];
		sri::FormatSummary(w, sri::Counts{}, sri::Mode::kOn, 1000.0, line, sizeof(line));
		const std::string s = line;
		Check(s.find("(on)") != std::string::npos && s.find("3 calls") != std::string::npos && s.find("5 created") != std::string::npos &&
		          s.find("8 entries") != std::string::npos,
		      "the counts");
		Check(s.find("3.000 ms") != std::string::npos, "3000 ticks at 1000 per ms");
		const sri::Counts window = sri::Window(w, c);
		Check(window.calls == 0 && window.created == 5 && window.ticks == 3000, "a window is what came after the last one");
		sri::FormatSummary(sri::Counts{}, sri::Counts{}, sri::Mode::kCheck, 0.0, line, sizeof(line));
		Check(std::string(line).find("(check)") != std::string::npos && std::string(line).find("0 calls") != std::string::npos, "an empty window without a clock");
	}

	Section("The check mode's tally");
	{
		sri::Counts c;
		sri::NoteCheck(c, 7, 7);
		sri::NoteCheck(c, 7, 8);
		Check(c.checked == 2 && c.disagreed == 1, "two compared, one different");
		char line[500];
		sri::FormatSummary(c, sri::Counts{}, sri::Mode::kCheck, 1000.0, line, sizeof(line));
		Check(std::string(line).find("2 compared, 1 different") != std::string::npos, "the summary says so");
	}
	return Failures();
}
