// The WAV reader's fill by windows against the game's loop written out (src/engine/sound/WavFillLogic.h).
#include <cstdint>
#include <cstring>
#include <vector>

#include "Check.h"
#include "engine/sound/WavFillLogic.h"

using namespace obng::engine::sound::wav_fill;

namespace {

// mmio as the reader sees it: a file's bytes handed out in windows of `window` bytes; an advance past the file's
// end succeeds with an empty window; `failAt` makes that advance (counted from 1) fail.
struct File {
	std::vector<std::uint8_t> bytes;
	std::uint32_t window = 8;
	std::uint32_t failAt = 0;
	std::uint32_t start = 0, next = 0, end = 0, advances = 0;

	bool AdvanceWindow() {
		++advances;
		if (failAt != 0 && advances == failAt) {
			return false;
		}
		start = end;
		const std::uint32_t left = static_cast<std::uint32_t>(bytes.size()) - start;
		end = start + (left < window ? left : window);
		next = start;
		return true;
	}
};

struct Port {
	File& file;
	std::uint32_t Available() const { return file.end - file.next; }
	void Take(std::uint8_t* to, std::uint32_t count) {
		std::memcpy(to, file.bytes.data() + file.next, count);
		file.next += count;
	}
	bool Advance() { return file.AdvanceWindow(); }
	void Zero(std::uint8_t* to, std::uint32_t count) { std::memset(to, 0, count); }
};

// The game's loop: per byte, "window empty and the advance fails" ends it; else one byte from the window.
bool GameLoop(File& file, std::uint8_t* destination, std::uint32_t count) {
	for (std::uint32_t i = 0; i < count; ++i) {
		if (file.next == file.end && !file.AdvanceWindow()) {
			return false;
		}
		if (file.next == file.end) {
			return true;  // the file ended early: the game reads behind its window from here on (not compared)
		}
		destination[i] = file.bytes[file.next++];
	}
	return true;
}

std::vector<std::uint8_t> Bytes(std::uint32_t count) {
	std::vector<std::uint8_t> bytes(count);
	for (std::uint32_t i = 0; i < count; ++i) {
		bytes[i] = static_cast<std::uint8_t>((i * 37u + 11u) ^ (i >> 3));
	}
	return bytes;
}

}  // namespace

int main() {
	Section("The same bytes as the game's loop, whatever the window and the first window's fill");
	for (const std::uint32_t size : {0u, 1u, 7u, 8u, 9u, 64u, 1000u}) {
		for (const std::uint32_t window : {1u, 3u, 8u, 4096u}) {
			for (const std::uint32_t before : {0u, 1u, 5u}) {  // bytes of the first window already taken (the chunk's header)
				File a{Bytes(size + before), window}, b{Bytes(size + before), window};
				if (before != 0) {
					a.AdvanceWindow();
					b.AdvanceWindow();
					const std::uint32_t skip = before < a.end ? before : a.end;
					a.next = b.next = skip;
				}
				const std::uint32_t count = size + before - (before != 0 ? a.next : 0);
				std::vector<std::uint8_t> game(count + 1, 0xEE), own(count + 1, 0xEE);
				const bool ok = GameLoop(a, game.data(), count);
				Port port{b};
				Counts counts;
				const Result result = Fill(own.data(), count, port, counts);
				Check(ok && result == Result::Filled && game == own && a.next == b.next && a.end == b.end && counts.bytes == count,
				      "bytes, the window left behind and the guard byte after the buffer");
			}
		}
	}

	Section("An advance that fails ends the fill as it ends the game's loop");
	File a{Bytes(40), 8, 3}, b{Bytes(40), 8, 3};
	std::vector<std::uint8_t> game(40, 0), own(40, 0);
	Port port{b};
	Counts counts;
	Check(!GameLoop(a, game.data(), 40) && Fill(own.data(), 40, port, counts) == Result::AdvanceFailed, "both fail");
	Check(game == own && counts.failed == 1 && counts.bytes == 16, "the bytes before the failure are the same");

	Section("A file that ends before its chunk: the rest is zero bytes");
	File c{Bytes(10), 8};
	std::vector<std::uint8_t> out(21, 0xEE);
	Port shortPort{c};
	Counts shortCounts;
	Check(Fill(out.data(), 20, shortPort, shortCounts) == Result::Filled, "not a failure");
	bool zeros = true;
	for (std::uint32_t i = 10; i < 20; ++i) {
		zeros = zeros && out[i] == 0;
	}
	Check(std::memcmp(out.data(), c.bytes.data(), 10) == 0 && zeros && out[20] == 0xEE, "ten bytes of the file, ten zero bytes, nothing behind the buffer");
	Check(shortCounts.shortFiles == 1 && shortCounts.zeroed == 10 && shortCounts.bytes == 10, "counted");

	Section("Nothing to copy");
	File d{Bytes(8), 8};
	Port emptyPort{d};
	Counts emptyCounts;
	std::uint8_t one = 0xEE;
	Check(Fill(&one, 0, emptyPort, emptyCounts) == Result::Filled && one == 0xEE && d.advances == 0, "no advance, no byte");
	return Failures();
}
