#include "Check.h"
#include "engine/sound/BirdPreloadLogic.h"

namespace b = obng::engine::sound::birds;
namespace fc = obng::engine::sound::file_cache;

void Switches() {
	Section("The preload requires a live cache and follows the stricter comparison setting");
	for (const auto cache : {fc::Mode::Off, fc::Mode::Check, fc::Mode::Route}) {
		for (unsigned value : {0u, 3u, ~0u}) Check(b::ModeOf(value, cache) == b::Mode::Off, "invalid or disabled");
	}
	for (unsigned value : {1u, 2u}) {
		Check(b::ModeOf(value, fc::Mode::Off) == b::Mode::Off, "no cache");
		Check(b::ModeOf(value, fc::Mode::Check) == b::Mode::Compare, "cache check always wins");
	}
	Check(b::ModeOf(1, fc::Mode::Route) == b::Mode::Compare, "only prepared opens compare");
	Check(b::ModeOf(2, fc::Mode::Route) == b::Mode::Serve, "serve");
}

void Paths() {
	Section("Only direct WAV files in the exact requested listing");
	std::string key;
	Check(fc::KeyOf("Data/Sound/FX/Ambient/Regions/Birds/Forest/Chirp.WAV", &key) &&
	      b::Candidate(key, b::kFolders[0]) && !b::Candidate(key, b::kFolders[1]), "case and separators use the cache key");
	const std::string dir = b::kFolders[1];
	for (const auto* leaf : {"", ".wav", ".x.wav", "a.mp3", "x.wav.tmp", "x/y.wav", "..\\x.wav", "c:x.wav", "*.wav", "?.wav"})
		Check(!b::Candidate(dir + leaf, dir), leaf);
	Check(!b::Candidate(dir + std::string("ab\0c.wav", 8), dir), "embedded zero");
	const std::string longest(fc::kPathMax - dir.size() - 5, 'x');
	Check(b::Candidate(dir + longest + ".wav", dir) && !b::Candidate(dir + longest + "x.wav", dir), "path limit includes terminator");
}

void Sizes() {
	Section("A partial read must not become a cache hit");
	fc::Bytes wav(44);
	std::memcpy(wav.data(), "RIFF\x24\0\0\0WAVE", 12);
	Check(b::Complete(wav), "matching header length");
	wav[0] = 0;
	Check(!b::Complete(wav), "wrong container");
	wav[0] = 'R';
	wav[8] = 0;
	Check(!b::Complete(wav), "wrong format");
	wav[8] = 'W';
	wav[7] = 0xff;
	Check(!b::Complete(wav), "large size");
	wav[7] = 0;
	wav.push_back(1);
	Check(!b::Complete(wav), "trailing bytes");
	wav[4]++;
	Check(b::Complete(wav), "odd length with matching size");
	wav.pop_back();
	Check(!b::Complete(wav) && !b::Complete({}), "truncation");
	b::Budget budget;
	budget.Added(b::kByteLimit - 1);
	Check(!budget.Full() && budget.Fits(1) && !budget.Fits(2), "last available byte");
	budget.Added(1);
	Check(budget.Full() && budget.files == 2, "byte limit");
	budget = {};
	budget.attempts = b::kMaxAttempts;
	Check(budget.Full(), "attempt limit even without usable files");
}

void Storage() {
	Section("Preparations never replace active entries or consume more than the free budget");
	const auto small = std::make_shared<fc::Bytes>(3, 10);
	const auto large = std::make_shared<fc::Bytes>(4, 20);
	fc::Store store(3, 7, 3);
	bool prepared = true;
	Check(!store.Find("a", &prepared) && !prepared, "miss clears provenance");
	Check(!store.Prepare("a", nullptr) && !store.Prepare("a", large) && !store.Refused("a"), "no negative entry");
	Check(store.Keep("x", large) == fc::Kept::TooLarge && !store.CanPrepare("x"), "respect refused files");
	Check(store.Keep("a", small) == fc::Kept::New && !store.Prepare("a", small), "playback got there first");
	Check(store.Prepare("b", small) && !store.Prepare("b", small) && !store.Prepare("c", small), "duplicate and no room");
	Check(store.Total() == 6 && store.Dropped() == 0, "no eviction");
	store.Keep("c", small);
	Check(store.Dropped() == 1 && !store.Find("b") && store.Find("a", &prepared) && !prepared, "unused entry evicted first");
	fc::Store two(3, 20, 2);
	two.Keep("a", small);
	Check(two.Prepare("b", small) && !two.Prepare("c", small), "file count limit");
	Check(two.Find("b", &prepared) == small && prepared, "prepared hit");
	two.Keep("c", small);
	Check(two.Find("b") && !two.Find("a"), "played entry promoted normally");
}

int main() {
	Switches();
	Paths();
	Sizes();
	Storage();
	return Failures();
}
