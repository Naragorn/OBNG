#pragma once
// [Route] WavFill: the WAV reader's copy of the sound's bytes into its DirectSound buffer, whole windows at a time
// (the plugin's WavFill.cpp patches the loop at 0x006AAFB2).
//
// The game (AudioManager::FillBufferFromWavFile 0x006AABD0, read 2026-12-09: the loop 0x006AAFC0 - 0x006AB001)
// copies the data chunk one byte a turn: is mmio's window empty (pchNext == pchEndRead) then mmioAdvance, else one
// byte from pchNext, both pointers kept in memory. Measured 2026-12-09 (the flight round the Imperial City, run
// obng-profile-ic-flight/20261209-090111): a grid move attaches 59 sounds in one frame, 29 ms in the reader.
//
// The same bytes reach the buffer (class A; the checks in tests/WavFillLogicTest.cpp run it against the game's loop
// written out). One difference on purpose: where the file ends before its data chunk does (mmioAdvance succeeds and
// leaves the window empty), the game copies what lies behind its window; here the rest is zero bytes.
// 64-bit clean: the bytes go through the port, counts are 32-bit as the chunk's size is.
#include <cstdint>

namespace obng::engine::sound::wav_fill {

enum class Result : std::uint8_t { Filled, AdvanceFailed };

struct Counts {
	std::uint64_t fills = 0, bytes = 0, advances = 0, failed = 0, shortFiles = 0, zeroed = 0;
};

// Source: std::uint32_t Available() - the bytes in mmio's window; void Take(std::uint8_t* to, std::uint32_t count)
// - copies them out and moves the window's start; bool Advance() - mmioAdvance, false when it fails;
// void Zero(std::uint8_t* to, std::uint32_t count).
template <class Source>
Result Fill(std::uint8_t* destination, std::uint32_t count, Source& source, Counts& counts) {
	++counts.fills;
	std::uint32_t done = 0;
	while (done < count) {
		std::uint32_t have = source.Available();
		if (have == 0) {
			++counts.advances;
			if (!source.Advance()) {
				++counts.failed;
				return Result::AdvanceFailed;
			}
			have = source.Available();
			if (have == 0) {
				++counts.shortFiles;
				counts.zeroed += count - done;
				source.Zero(destination + done, count - done);
				break;
			}
		}
		const std::uint32_t take = have < count - done ? have : count - done;
		source.Take(destination + done, take);
		done += take;
		counts.bytes += take;
	}
	return Result::Filled;
}

}  // namespace obng::engine::sound::wav_fill
