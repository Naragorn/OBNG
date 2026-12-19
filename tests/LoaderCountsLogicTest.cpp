// The loader's counts as the hang watch reads them (src/engine/diagnostics/LoaderCountsLogic.h), over a made-up game.

#include <cstdint>
#include <cstring>
#include <map>

#include "Check.h"
#include "engine/diagnostics/LoaderCountsLogic.h"

using namespace obng::engine::diagnostics::loader_counts;

namespace {

using Game = std::map<std::uint32_t, std::uint32_t>;

bool ReadGame(const Game& game, Counts& out) {
	return Read([&](std::uint32_t at, std::uint32_t& word) {
		const auto found = game.find(at);
		if (found == game.end()) {
			return false;
		}
		word = found->second;
		return true;
	}, out);
}

void PutThread(Game& game, std::uint32_t at, std::uint32_t id, std::uint32_t wake, std::uint32_t pause) {
	game[at + 0x08] = id;
	game[at + 0x0C] = wake;
	game[at + 0x18] = pause;
}

Game Whole() {
	Game game;
	const std::uint32_t manager = 0x10000, buckets = 0x11000, threads = 0x12000, post = 0x13000, models = 0x14000, clone = 0x15000, queue = 0x16000;
	game[kManagerAt] = manager;
	game[manager] = kManagerVtable;
	game[manager + 0x18] = 7;
	game[manager + 0x1C] = 0;
	game[manager + 0x20] = 1;
	game[manager + 0x24] = 1;
	game[manager + 0x28] = threads;
	game[manager + 0x2C] = buckets;
	game[manager + 0x34] = post;
	game[manager + 0x38] = 4;
	for (unsigned i = 0; i < kBuckets; ++i) {
		game[buckets + i * 4] = 0;
	}
	game[buckets + 0 * 4] = 2;
	game[buckets + 14 * 4] = 1;  // the last one of priority 4
	game[buckets + 15 * 4] = 4;  // the first one of priority 5
	game[threads] = 0x17000;
	PutThread(game, 0x17000, 436, 0, 1);
	game[post + 0x18] = 3;
	game[kModelLoaderAt] = models;
	game[models + 0x18] = clone;
	PutThread(game, clone, 440, 1, 0);
	game[clone + 0x24] = 5;
	game[clone + 0x28] = queue;
	game[queue + 0x18] = 6;
	return game;
}

}  // namespace

int main() {
	Section("Every count from its place");
	Counts counts;
	Check(ReadGame(Whole(), counts), "the whole game reads");
	Check(counts.tasks == 7 && counts.postProcess == 3 && counts.clonesQueued == 6 && counts.clonesRunning == 5, "the four counts");
	Check(counts.threads == 1 && counts.shown == 1 && counts.loader[0].id == 436 && counts.loader[0].wake == 0 && counts.loader[0].pause == 1, "the loader thread");
	Check(counts.clone.id == 440 && counts.clone.wake == 1 && counts.clone.pause == 0 && counts.pausesAsked == 1, "the clone thread and the pauses");

	Section("The tasks a load waits for");
	Check(TasksUpTo(counts, 0) == 2 && TasksUpTo(counts, 4) == 3 && TasksUpTo(counts, 5) == 7, "its priority's three buckets and all before");
	Check(TasksUpTo(counts, 6) == 7, "never past the array");

	Section("Objects that are not there");
	for (const auto& word : Whole()) {
		Game game = Whole();
		game.erase(word.first);
		Counts part;
		Check(!ReadGame(game, part), "a word that cannot be read: no counts");
	}
	Game other = Whole();
	other[0x10000] = kManagerVtable + 4;
	Check(!ReadGame(other, counts), "another class's object: no counts");
	Game early = Whole();
	early[kManagerAt] = 0;
	Check(!ReadGame(early, counts), "no manager yet: no counts");

	Section("More threads than shown");
	Game many = Whole();
	many[0x10024] = 9;
	for (unsigned i = 0; i < kThreadsShown; ++i) {
		many[0x12000 + i * 4] = 0x17000;
	}
	Check(ReadGame(many, counts) && counts.threads == 9 && counts.shown == kThreadsShown, "the first four");

	Section("The line");
	ReadGame(Whole(), counts);
	char line[700];
	Describe(counts, line, sizeof(line));
	Check(std::strstr(line, "a load waits for priority 4 and below: 3 tasks, 3 for the main thread, 6 clones queued, 5 cloning") != nullptr, "the four counts of the wait");
	Check(std::strstr(line, "loader 436 wake 0 pause 1, clone thread 440 wake 1 pause 0") != nullptr, "the threads");
	counts.waitingFor = kPriorities;
	Describe(counts, line, sizeof(line));
	Check(std::strncmp(line, "no load waits: 7 tasks", 22) == 0, "no load waiting");
	char small[20];
	Describe(counts, small, sizeof(small));
	Check(std::strlen(small) == sizeof(small) - 1, "a short buffer is kept to");
	return Failures();
}
