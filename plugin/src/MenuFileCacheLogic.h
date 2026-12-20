#pragma once
// [Route] MenuFileCache: menu XML read, stripped and scanned for includes at every open.
//
// Read 2026-12-07 from the binary and tes4decomp (Oblivion/Interface/Menu.cpp:380, Tile.cpp:410 and :2388):
// Tile::ParseFile (0x0058DBD0) asks Menu::GetXML(name, false) (0x00585220, cdecl, ret) for the file's text. GetXML looks the
// name's last path part up in Menu::XMLHash, which nothing fills (every caller passes abAdd = false: ParseFile and
// AddIncludeDirectives, the only two callers), and so CompressAndStoreXML (0x00584F10) opens the file through the file
// finder, reads it whole and strips it, at every open. It returns a new XMLStorage { size, bytes } (8 bytes, from the game's
// heap 0x00401F00); the caller deletes it with its bytes (0x00401F20). ParseFile then calls AddIncludeDirectives
// (0x00589110, cdecl(storage, delete)), which moves a window over every byte and compares it with "<INCLUDE" by __stricmp,
// and returns its input unchanged when it found none.
//
//   0 off: the game's own.
//   1 observe: the game's own, timed per file name: ParseFile, GetXML (read and strip), AddIncludeDirectives.
//   2 on: GetXML answers from a cache of the stripped bytes, as a copy from the game's own heap that the caller may free
//     (the first open of a file is the game's read, kept); AddIncludeDirectives returns its input at once when a fast scan
//     finds no "<include" (the game's function runs when one is there).
//   3 check: the game's own runs for both; the kept bytes are compared with what GetXML returned, the scan's answer with
//     what AddIncludeDirectives returned; the game's results are used.
//
// A file can change during a session (a loose file edited, added or removed under a running game): the cache keeps the
// loose file's size and write time with the entry, looks them up again at every open, and takes any difference as
// stale - the entry is dropped and the game reads again. A file inside an archive does not change in a session.
//
// Class A (the same bytes to the parser, the same answer from the include function).

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace obng::plugin::menu_file_cache {

enum class Mode { kOff, kObserve, kOn, kCheck };

constexpr Mode ModeFromIni(int value) { return value == 1 ? Mode::kObserve : value == 2 ? Mode::kOn : value == 3 ? Mode::kCheck : Mode::kOff; }

constexpr const char* ModeName(Mode mode) { return mode == Mode::kObserve ? "observe" : mode == Mode::kOn ? "on" : mode == Mode::kCheck ? "check" : "off"; }

constexpr std::uint32_t kMaxEntryBytes = 4u * 1024u * 1024u;
constexpr std::uint32_t kBudgetBytes = 32u * 1024u * 1024u;
constexpr int kMaxFiles = 64;

// The whole path as the caller gave it, lower case, one kind of slash.
inline std::string KeyOf(const char* path) {
	std::string key;
	if (path == nullptr) {
		return key;
	}
	for (const char* p = path; *p != '\0'; ++p) {
		char c = *p == '/' ? '\\' : *p;
		if (c >= 'A' && c <= 'Z') {
			c = static_cast<char>(c + ('a' - 'A'));
		}
		key += c;
	}
	return key;
}

struct Stamp {
	bool exists = false;  // a loose file at the path
	std::uint64_t size = 0;
	std::uint64_t writeTime = 0;
};

inline bool SameStamp(const Stamp& a, const Stamp& b) {
	if (a.exists != b.exists) {
		return false;
	}
	return !a.exists || (a.size == b.size && a.writeTime == b.writeTime);
}

enum class Lookup { kMiss, kHit, kStale };
enum class StoreResult { kStored, kNoKey, kNoBytes, kTooBig, kBudget };
enum class Difference { kNone, kMissing, kChanged };

struct Entry {
	std::string bytes;
	Stamp stamp;
};

struct Counts {
	std::uint64_t hits = 0;
	std::uint64_t misses = 0;
	std::uint64_t stale = 0;
	std::uint64_t refused = 0;
	std::uint64_t reads = 0;      // the game's reads in on and check
	std::uint64_t served = 0;     // copies handed out
	std::uint64_t servedBytes = 0;
	std::uint64_t compared = 0;   // check: kept bytes against the game's
	std::uint64_t mismatches = 0;
	std::uint64_t includeSkipped = 0;  // the include function not run (on, no include)
	std::uint64_t includeCalled = 0;   // the game's include function run
	std::uint64_t includeDisagreed = 0;
	std::uint64_t entries = 0;
	std::uint64_t bytes = 0;
};

inline bool SameBytes(const std::string& kept, const char* bytes, std::uint32_t size) {
	if (kept.size() != size) {
		return false;
	}
	return size == 0 || (bytes != nullptr && std::memcmp(kept.data(), bytes, size) == 0);
}

class Cache {
public:
	// The entry for `key` if it is there and its loose file is as it was; a changed one is dropped and reported stale.
	Lookup Find(const std::string& key, const Stamp& now, const Entry** out) {
		*out = nullptr;
		const auto it = map_.find(key);
		if (it == map_.end()) {
			++counts_.misses;
			return Lookup::kMiss;
		}
		if (!SameStamp(it->second.stamp, now)) {
			Drop(it);
			++counts_.stale;
			return Lookup::kStale;
		}
		++counts_.hits;
		*out = &it->second;
		return Lookup::kHit;
	}

	StoreResult Store(const std::string& key, const char* bytes, std::uint32_t size, const Stamp& stamp) {
		if (key.empty()) {
			++counts_.refused;
			return StoreResult::kNoKey;
		}
		if (bytes == nullptr || size == 0) {
			++counts_.refused;
			return StoreResult::kNoBytes;
		}
		if (size > kMaxEntryBytes) {
			++counts_.refused;
			return StoreResult::kTooBig;
		}
		const auto it = map_.find(key);
		const std::uint64_t held = it != map_.end() ? it->second.bytes.size() : 0;
		if (counts_.bytes - held + size > kBudgetBytes) {
			++counts_.refused;
			return StoreResult::kBudget;
		}
		if (it == map_.end()) {
			++counts_.entries;
		}
		Entry& e = map_[key];
		e.bytes.assign(bytes, size);
		e.stamp = stamp;
		counts_.bytes = counts_.bytes - held + size;
		return StoreResult::kStored;
	}

	// Whether the kept bytes for `key` are these (no counting, no stamp: the check mode's compare).
	bool Equals(const std::string& key, const char* bytes, std::uint32_t size) const {
		const auto it = map_.find(key);
		return it != map_.end() && SameBytes(it->second.bytes, bytes, size);
	}

	// A check hit predicts a successful read. Compare even if the game returned no storage or no data.
	Difference NoteRead(const std::string& key, const Stamp& stamp, const char* bytes, std::uint32_t size, bool compare) {
		++counts_.reads;
		if (!compare) {
			Store(key, bytes, size, stamp);
			return Difference::kNone;
		}
		++counts_.compared;
		if (Equals(key, bytes, size)) {
			return Difference::kNone;
		}
		++counts_.mismatches;
		if (Store(key, bytes, size, stamp) != StoreResult::kStored) {
			const auto it = map_.find(key);
			if (it != map_.end()) {
				Drop(it);
			}
		}
		return bytes == nullptr ? Difference::kMissing : Difference::kChanged;
	}

	const Counts& Totals() const { return counts_; }
	Counts& Mutable() { return counts_; }

private:
	std::unordered_map<std::string, Entry> map_;
	Counts counts_;

	void Drop(decltype(map_)::iterator it) {
		counts_.bytes -= it->second.bytes.size();
		--counts_.entries;
		map_.erase(it);
	}
};

enum class ReadAction { kRead, kReadTimed, kServe, kReadAndStore, kReadAndCompare };

// What GetXML does. abAdd (the game's own hash is to be filled) is never taken over.
constexpr ReadAction DecideRead(Mode mode, bool addRequested, Lookup lookup) {
	return addRequested || mode == Mode::kOff                              ? ReadAction::kRead
	       : mode == Mode::kObserve                                         ? ReadAction::kReadTimed
	       : lookup == Lookup::kHit                                         ? (mode == Mode::kOn ? ReadAction::kServe : ReadAction::kReadAndCompare)
	                                                                        : ReadAction::kReadAndStore;
}

// Whether the text holds "<include" in any case: what the game's per-byte window finds (read: the window holds the last
// eight bytes, a byte above 0x60 lowered by 0x20, compared with "<INCLUDE" by __stricmp; bytes above 0x60 that are no
// letters become no letter of the word, so the match is the ASCII case-insensitive one).
inline bool HasInclude(const std::uint8_t* data, std::size_t length) {
	if (data == nullptr || length < 8) {
		return false;
	}
	static const char kWord[] = "include";
	const std::uint8_t* const last = data + length - 8;
	for (const std::uint8_t* p = data; p <= last;) {
		p = static_cast<const std::uint8_t*>(std::memchr(p, '<', static_cast<std::size_t>(last - p) + 1));
		if (p == nullptr) {
			return false;
		}
		int i = 0;
		for (; i < 7; ++i) {
			std::uint8_t c = p[1 + i];
			if (c >= 'A' && c <= 'Z') {
				c = static_cast<std::uint8_t>(c + ('a' - 'A'));
			}
			if (c != static_cast<std::uint8_t>(kWord[i])) {
				break;
			}
		}
		if (i == 7) {
			return true;
		}
		++p;
	}
	return false;
}

enum class IncludeAction { kCallOriginal, kReturnInput, kCallAndCompare, kCallTimed };

constexpr IncludeAction DecideInclude(Mode mode, bool found) {
	return mode == Mode::kOn ? (found ? IncludeAction::kCallOriginal : IncludeAction::kReturnInput)
	       : mode == Mode::kCheck ? IncludeAction::kCallAndCompare
	       : mode == Mode::kObserve ? IncludeAction::kCallTimed
	                                : IncludeAction::kCallOriginal;
}

// The game's function returns its input when it found no include and a new storage when it found one (the flag is set at
// the match, even when the tag is malformed and the function gives up).
constexpr bool IncludeAgrees(bool found, bool resultIsNew) { return found == resultIsNew; }

enum class Kind { kParse, kRead, kInclude };

struct FileStats {
	std::string key;
	std::uint64_t parses = 0, parseTicks = 0;
	std::uint64_t reads = 0, readTicks = 0;
	std::uint64_t includes = 0, includeTicks = 0;
};

struct Totals {
	std::uint64_t parses = 0, parseTicks = 0;
	std::uint64_t reads = 0, readTicks = 0;
	std::uint64_t includes = 0, includeTicks = 0;
	std::uint64_t bytes = 0;
};

class Observer {
public:
	void Note(Kind kind, const char* key, std::uint64_t ticks, std::uint64_t bytes) {
		switch (kind) {
			case Kind::kParse: ++sum_.parses; sum_.parseTicks += ticks; break;
			case Kind::kRead: ++sum_.reads; sum_.readTicks += ticks; sum_.bytes += bytes; break;
			case Kind::kInclude: ++sum_.includes; sum_.includeTicks += ticks; break;
		}
		FileStats* f = Find(key != nullptr ? key : "");
		if (f == nullptr) {
			return;
		}
		switch (kind) {
			case Kind::kParse: ++f->parses; f->parseTicks += ticks; break;
			case Kind::kRead: ++f->reads; f->readTicks += ticks; break;
			case Kind::kInclude: ++f->includes; f->includeTicks += ticks; break;
		}
	}

	const Totals& Sum() const { return sum_; }
	int Files() const { return static_cast<int>(files_.size()); }

	// The i-th file by ParseFile time, heaviest first; null past the end.
	const FileStats* Top(int i) const {
		if (i < 0 || i >= Files()) {
			return nullptr;
		}
		std::vector<const FileStats*> order;
		for (const FileStats& f : files_) {
			order.push_back(&f);
		}
		std::stable_sort(order.begin(), order.end(), [](const FileStats* a, const FileStats* b) { return a->parseTicks > b->parseTicks; });
		return order[static_cast<std::size_t>(i)];
	}

	void Reset() {
		files_.clear();
		sum_ = Totals{};
	}

private:
	FileStats* Find(const char* key) {
		for (FileStats& f : files_) {
			if (f.key == key) {
				return &f;
			}
		}
		if (static_cast<int>(files_.size()) >= kMaxFiles) {
			return nullptr;
		}
		files_.push_back(FileStats{});
		files_.back().key = key;
		return &files_.back();
	}

	std::vector<FileStats> files_;
	Totals sum_;
};

inline int FormatObserve(const Observer& obs, double ticksPerMs, char* out, std::size_t size) {
	const Totals& t = obs.Sum();
	const auto ms = [ticksPerMs](std::uint64_t ticks) { return ticksPerMs > 0.0 ? static_cast<double>(ticks) / ticksPerMs : 0.0; };
	const FileStats* top = obs.Top(0);
	return std::snprintf(out, size,
	                     "Route: menu file cache (observe) - %llu parses %.1f ms; %llu reads and strips %.1f ms (%llu bytes); %llu include scans %.1f ms; %d files%s%s (%llu parses, %.1f ms)",
	                     static_cast<unsigned long long>(t.parses), ms(t.parseTicks), static_cast<unsigned long long>(t.reads), ms(t.readTicks),
	                     static_cast<unsigned long long>(t.bytes), static_cast<unsigned long long>(t.includes), ms(t.includeTicks), obs.Files(),
	                     top != nullptr ? ", the heaviest " : "", top != nullptr ? top->key.c_str() : "", static_cast<unsigned long long>(top != nullptr ? top->parses : 0),
	                     ms(top != nullptr ? top->parseTicks : 0));
}

inline int FormatRoute(const Counts& c, Mode mode, std::uint64_t heldBytes, int files, char* out, std::size_t size) {
	return std::snprintf(out, size,
	                     "Route: menu file cache (%s) - %llu served (%llu bytes), %llu read by the game (%llu stale, %llu not kept); %llu compared, %llu different; "
	                     "include scan: %llu skipped, %llu by the game's function, %llu different; %d files, %llu bytes held",
	                     ModeName(mode), static_cast<unsigned long long>(c.served), static_cast<unsigned long long>(c.servedBytes), static_cast<unsigned long long>(c.reads),
	                     static_cast<unsigned long long>(c.stale), static_cast<unsigned long long>(c.refused), static_cast<unsigned long long>(c.compared),
	                     static_cast<unsigned long long>(c.mismatches), static_cast<unsigned long long>(c.includeSkipped), static_cast<unsigned long long>(c.includeCalled),
	                     static_cast<unsigned long long>(c.includeDisagreed), files, static_cast<unsigned long long>(heldBytes));
}

}  // namespace obng::plugin::menu_file_cache
