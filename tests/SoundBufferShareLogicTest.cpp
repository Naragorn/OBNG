// Which sound buffers are kept as masters (src/engine/sound/SoundBufferShareLogic.h).
#include <cstdint>
#include <string>
#include <vector>

#include "Check.h"
#include "engine/sound/SoundBufferShareLogic.h"

using namespace obng::engine::sound::buffer_share;

namespace {

Master Of(std::uintptr_t buffer, std::uint32_t bytes) {
	Master master;
	master.buffer = buffer;
	master.bytes = bytes;
	master.duration = 100;
	return master;
}

}  // namespace

int main() {
	Section("A key: the name in lower case, the type's flag bits, the manager's focus bit");
	Check(Key("Data\\Sound\\FX\\Bell.WAV", 0x2, false) == Key("data\\sound\\fx\\bell.wav", 0x2, false), "the case of the name does not matter");
	Check(Key("a.wav", 0x2, false) != Key("a.wav", 0x6, false) && Key("a.wav", 0x2, false) != Key("a.wav", 0x1, false), "another type's flags are another buffer");
	Check(Key("a.wav", 0x2, false) == Key("a.wav", 0x2 | 0x800 | 0x1000, false), "bits the reader does not read are not in the key");
	Check(Key("a.wav", 0x102, false) != Key("a.wav", 0x2, false) && Key("a.wav", 0x2, true) != Key("a.wav", 0x2, false), "0x100 and the focus bit are");
	Check(Key("a.wav", 2, false) != Key("b.wav", 2, false) && Key(nullptr, 2, false) == Key("", 2, false), "another file; no name is an empty one");

	Section("Kept and found");
	Cache cache;
	std::vector<std::uintptr_t> release;
	Check(cache.Find("x") == nullptr && cache.Size() == 0, "nothing at first");
	cache.Keep("x", Of(11, 1000), release);
	const Master* found = cache.Find("x");
	Check(found != nullptr && found->buffer == 11 && found->bytes == 1000 && found->duration == 100 && release.empty(), "the master as kept");
	Check(cache.Size() == 1 && cache.Bytes() == 1000, "counted");
	cache.Keep("x", Of(12, 500), release);
	Check(release == std::vector<std::uintptr_t>{11} && cache.Find("x")->buffer == 12 && cache.Bytes() == 500 && cache.Size() == 1, "a key kept again lets go of its old buffer");

	Section("What fits");
	Check(!Cache::Fits(0) && Cache::Fits(1) && Cache::Fits(kLargestBytes) && !Cache::Fits(kLargestBytes + 1), "nothing empty, nothing over the largest");

	Section("Over the budget the least recently used go first");
	Cache full;
	release.clear();
	const std::uint32_t each = 16u << 20;  // six fit in 96 MiB
	for (std::uintptr_t i = 1; i <= 6; ++i) {
		full.Keep("k" + std::to_string(i), Of(i, each), release);
	}
	Check(release.empty() && full.Size() == 6 && full.Bytes() == kBudgetBytes, "six of 16 MiB fill the budget");
	Check(full.Find("k1") != nullptr, "the first is used again");
	full.Keep("k7", Of(7, each), release);
	Check(release == std::vector<std::uintptr_t>{2} && full.Find("k2") == nullptr && full.Find("k1") != nullptr && full.Find("k7") != nullptr, "the second, not the first, went");
	full.Keep("k8", Of(8, 1), release);
	Check(release.size() == 2 && release[1] == 3 && full.Bytes() <= kBudgetBytes, "one more byte over lets go of the next oldest");

	Section("Never more masters than the most");
	Cache many;
	release.clear();
	for (std::uintptr_t i = 1; i <= kMostMasters + 3; ++i) {
		many.Keep("m" + std::to_string(i), Of(i, 10), release);
	}
	Check(many.Size() == kMostMasters && release.size() == 3 && release[0] == 1 && release[2] == 3, "the three oldest went");

	Section("A master whose duplicate failed is forgotten");
	Check(cache.Forget("x") == 12 && cache.Find("x") == nullptr && cache.Bytes() == 0 && cache.Forget("x") == 0, "handed back once");
	return Failures();
}
