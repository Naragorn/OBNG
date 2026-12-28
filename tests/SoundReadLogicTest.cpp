#include "Check.h"
#include "engine/sound/SoundReadLogic.h"

#include <algorithm>
#include <array>
#include <limits>

namespace fc = obng::engine::sound::file_cache;

namespace {

fc::Bytes Wave(std::size_t n, std::uint32_t payload) {
	fc::Bytes bytes(n, 0x7b);
	if (n < 12) return bytes;
	std::memcpy(bytes.data(), "RIFF", 4);
	std::memcpy(bytes.data() + 8, "WAVE", 4);
	for (int i = 0; i != 4; ++i) bytes[4 + i] = static_cast<std::uint8_t>(payload >> (8 * i));
	return bytes;
}

fc::ReadResult Fill(fc::Bytes& dest, const fc::Bytes& source, bool reserve, int end = 0, std::size_t step = 65536) {
	std::size_t pos{};
	fc::Bytes chunk(65536);
	return fc::ReadContents(dest, chunk, reserve, [&](std::span<std::uint8_t> block) {
		const auto n = std::min({block.size(), step, source.size() - pos});
		if (!n) return end;
		std::memcpy(block.data(), source.data() + pos, n);
		pos += n;
		return static_cast<int>(n);
	});
}

void Header() {
	Check(!fc::WaveSize({}) && !fc::WaveSize(Wave(11, 40)), "short headers");
	Check(!fc::WaveSize(Wave(12, 35)) && fc::WaveSize(Wave(12, 36)) == 44, "smallest hint");
	Check(fc::WaveSize(Wave(12, fc::kFileMax - 8)) == fc::kFileMax, "largest hint");
	Check(!fc::WaveSize(Wave(12, fc::kFileMax - 7)) && !fc::WaveSize(Wave(12, UINT32_MAX)), "do not wrap or over-reserve");
	for (const int byte : {1, 8}) {
		auto bytes = Wave(12, 100);
		bytes[byte] = 0;
		Check(!fc::WaveSize(bytes), "both signatures required");
	}
}

void BytesAndEOF() {
	for (const auto size : {0u, 44u, 261u, 65535u, 65536u, 65537u, 173407u, 1048576u}) {
		const auto file = Wave(size, size - 8);
		for (bool reserve : {false, true}) {
			fc::Bytes out;
			Check(Fill(out, file, reserve) == fc::ReadResult::Complete && out == file, "the same bytes up to EOF");
		}
	}
	for (std::uint32_t declared : {0u, 72000u, 900000u, UINT32_MAX}) {
		const auto file = Wave(112233, declared);
		fc::Bytes actual;
		Check(Fill(actual, file, true) == fc::ReadResult::Complete && actual == file, "header size does not decide EOF");
	}
	const auto source = Wave(175453, 175445);
	fc::Bytes actual;
	Check(Fill(actual, source, true, 0, 261) == fc::ReadResult::Complete && actual == source, "0x105 bytes is a valid short read");
}

void Refusal() {
	fc::Store store;
	auto data = std::make_shared<fc::Bytes>();
	const auto big = Wave(fc::kFileMax + 1, fc::kFileMax - 7);
	const auto tooLarge = Fill(*data, big, true);
	Check(tooLarge == fc::ReadResult::TooLarge && data->size() <= fc::kFileMax, "stop before allocating for an oversized suffix");
	Check(!fc::KeepRead(store, "big", data, tooLarge) && store.Refused("big") && !store.Find("big"), "large files bypass the cache");
	for (int bad : {-1, 65537}) {
		data->clear();
		const auto result = Fill(*data, Wave(65536, 200000), true, bad);
		Check(result == fc::ReadResult::Invalid && !fc::KeepRead(store, "bad", data, result), "never cache a prefix on error");
		Check(!store.Find("bad") && !store.Refused("bad"), "a transient failure can retry");
	}
	Check(!fc::KeepRead(store, "bad", data, fc::ReadResult::NoMemory) && !store.Refused("bad"), "allocation failure can retry");
	data->clear();
	Check(Fill(*data, Wave(98, 90), true) == fc::ReadResult::Complete, "reopen complete");
	Check(fc::KeepRead(store, "bad", data, fc::ReadResult::Complete) && store.Find("bad") == data, "retry succeeds");
	store.RefuseLarge("bad");
	Check(!store.Refused("bad"), "do not blacklist another completed fill");
}

void Capacity() {
	fc::Store store(40, 50, 2);
	auto a = std::make_shared<fc::Bytes>(13);
	a->reserve(61);
	auto b = std::make_shared<fc::Bytes>(25);
	b->reserve(37);
	Check(store.Prepare("a", a) && store.Reserved() == a->capacity(), "prepared allocation counted");
	Check(!store.Prepare("a", b) && store.Keep("a", b) == fc::Kept::Already && store.Reserved() == a->capacity(), "duplicates ignored");
	Check(store.Keep("b", b) == fc::Kept::New && store.Reserved() == a->capacity() + b->capacity(), "allocated and used differ");
	Check(store.Keep("c", b) == fc::Kept::New && !store.Find("a") && store.Total() == 50 && store.Reserved() == 2*b->capacity(),
	      "eviction subtracts the old capacity, never changes the logical budget");
}

}  // namespace

int main() {
	Header();
	BytesAndEOF();
	Refusal();
	Capacity();
	return Failures();
}
