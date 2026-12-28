#pragma once

// The header guides allocation only. EOF and the game's byte counts
// decide what the cache will serve, including any trailing data.
#include "SoundFileCacheLogic.h"

#include <cstring>
#include <new>
#include <span>

namespace obng::engine::sound::file_cache {

enum class ReadResult { Complete, TooLarge, Invalid, NoMemory };

inline std::size_t WaveSize(std::span<const std::uint8_t> header) {
	if (header.size() < 12 || std::memcmp(header.data(), "RIFF", 4) || std::memcmp(header.data() + 8, "WAVE", 4)) return 0;
	const std::uint32_t payload = header[4] | (std::uint32_t(header[5]) << 8) | (std::uint32_t(header[6]) << 16) |
	                              (std::uint32_t(header[7]) << 24);
	if (payload < 36 || payload > kFileMax - 8) return 0;
	return static_cast<std::size_t>(payload) + 8;
}

// Each call of read supplies the next actual byte count, just as on
// MMIOM_READ. A bad count must not turn a prefix into a cached file.
template<class Read>
ReadResult ReadContents(Bytes& bytes, std::span<std::uint8_t> chunk, bool reserve, Read&& read) {
	if (chunk.empty() || !bytes.empty()) return ReadResult::Invalid;
	std::size_t hint = 0;
	for (;;) {
		const auto got = read(chunk);
		if (got < 0 || static_cast<std::uint64_t>(got) > chunk.size()) return ReadResult::Invalid;
		const auto n = static_cast<std::size_t>(got);
		if (n > kFileMax - bytes.size()) return ReadResult::TooLarge;
		try {
			if (!n) {
				// Don't retain space requested by an inaccurate header.
				if (hint && hint != bytes.size() && bytes.size() < bytes.capacity()) bytes.shrink_to_fit();
				return ReadResult::Complete;
			}
			if (reserve && bytes.empty() && n == chunk.size()) {
				hint = WaveSize(chunk);
				if (hint > n) bytes.reserve(hint);
			}
			bytes.insert(bytes.end(), chunk.data(), chunk.data() + n);
		} catch (const std::bad_alloc&) {
			return ReadResult::NoMemory;
		}
	}
}

// A failed read is retryable. Only files known to exceed the limit
// should bypass another fill attempt after the game reopens them.
inline bool KeepRead(Store& store, const std::string& key, const std::shared_ptr<const Bytes>& bytes, ReadResult result) {
	if (result == ReadResult::TooLarge) store.RefuseLarge(key);
	return result == ReadResult::Complete && store.Keep(key, bytes) != Kept::TooLarge;
}

}  // namespace obng::engine::sound::file_cache
