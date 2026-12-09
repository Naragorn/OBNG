#pragma once
// [Route] SoundBufferShare: a WAV file's bytes are kept once in DirectSound and every further sound of the same file
// is a duplicate of that buffer (IDirectSound::DuplicateSoundBuffer shares the memory) instead of a new buffer made
// and filled - the plugin's SoundBufferShare.cpp, at the WAV reader's entry 0x006AABD0.
//
// Why (measured 2026-12-09, the flight round the Imperial City, runs obng-profile-ic-flight/20261209-091130 and
// -092009): the game made 1880 buffers of 304 MiB in two minutes, each its own copy; a grid move at the harbour made
// 59 in one frame, 12.6 ms in the reader with the copy itself already cheap ([Route] WavFill) - what is left is
// DirectSound making and zeroing a buffer each time.
//
// This header: which masters are kept. A key is the file's name as the game asks for it (lower case) with the bits
// of the sound's type that choose the buffer's flags; the least recently used masters go first when the budget is
// passed. Handles are the plugin's (a master buffer's pointer as a number). 64-bit clean.
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace obng::engine::sound::buffer_share {

constexpr std::uint32_t kLargestBytes = 16u << 20;  // a file larger than this is not kept (the game's own way)
constexpr std::uint64_t kBudgetBytes = 96ull << 20; // all masters together
constexpr std::size_t kMostMasters = 512;
// The bits of a sound's type the reader reads for the buffer's flags (0x006AADB8 - 0x006AAE27: 1, 2, 4, 0x10A).
constexpr std::uint32_t kTypeBits = 0x10F;

struct Format {  // WAVEFORMATEX's eighteen bytes as the reader hands them on
	std::uint8_t bytes[18] = {};
};

struct Master {
	std::uintptr_t buffer = 0;  // the plugin's duplicate that keeps the memory alive
	std::uint32_t flags = 0;    // DSBUFFERDESC::dwFlags
	std::uint32_t bytes = 0;    // dwBufferBytes
	std::uint16_t duration = 0; // the reader's answer, milliseconds
	Format format;
	std::uint64_t used = 0;     // the cache's clock at the last use
};

struct Counts {
	std::uint64_t asked = 0, shared = 0, made = 0, kept = 0, dropped = 0, tooLarge = 0, duplicateFailed = 0, sharedBytes = 0;
};

inline std::string Key(const char* name, std::uint32_t type, bool globalFocus) {
	std::string key;
	for (const char* c = name; c != nullptr && *c != 0; ++c) {
		key.push_back(*c >= 'A' && *c <= 'Z' ? static_cast<char>(*c + ('a' - 'A')) : *c);
	}
	key.push_back('|');
	key += std::to_string(type & kTypeBits);
	key.push_back(globalFocus ? 'g' : '-');
	return key;
}

class Cache {
public:
	// The master of a key, marked used; nullptr when there is none.
	const Master* Find(const std::string& key) {
		const auto found = masters_.find(key);
		if (found == masters_.end()) {
			return nullptr;
		}
		found->second.used = ++clock_;
		return &found->second;
	}

	// Whether a buffer of this size is kept at all.
	static constexpr bool Fits(std::uint32_t bytes) { return bytes != 0 && bytes <= kLargestBytes; }

	// Keeps a master; the buffers to let go of (the key's old one, the least recently used over the budget) are
	// appended to `release`.
	void Keep(const std::string& key, Master master, std::vector<std::uintptr_t>& release) {
		const auto old = masters_.find(key);
		if (old != masters_.end()) {
			bytes_ -= old->second.bytes;
			release.push_back(old->second.buffer);
			masters_.erase(old);
		}
		master.used = ++clock_;
		bytes_ += master.bytes;
		masters_.emplace(key, master);
		while (masters_.size() > 1 && (bytes_ > kBudgetBytes || masters_.size() > kMostMasters)) {
			auto oldest = masters_.end();
			for (auto it = masters_.begin(); it != masters_.end(); ++it) {
				if (it->first != key && (oldest == masters_.end() || it->second.used < oldest->second.used)) {
					oldest = it;
				}
			}
			if (oldest == masters_.end()) {
				break;
			}
			bytes_ -= oldest->second.bytes;
			release.push_back(oldest->second.buffer);
			masters_.erase(oldest);
		}
	}

	// A master whose duplicate failed is forgotten; its buffer is handed back for release.
	std::uintptr_t Forget(const std::string& key) {
		const auto found = masters_.find(key);
		if (found == masters_.end()) {
			return 0;
		}
		const std::uintptr_t buffer = found->second.buffer;
		bytes_ -= found->second.bytes;
		masters_.erase(found);
		return buffer;
	}

	std::size_t Size() const { return masters_.size(); }
	std::uint64_t Bytes() const { return bytes_; }

private:
	std::unordered_map<std::string, Master> masters_;
	std::uint64_t bytes_ = 0;
	std::uint64_t clock_ = 0;
};

}  // namespace obng::engine::sound::buffer_share
