#pragma once
// [Route] MenuFileCache=0|1|2|3 (MenuFileCacheLogic.h has the reading and the rules): the menu XML's read and strip at every
// open (Menu::GetXML 0x00585220) and the include scan over its text (Tile::AddIncludeDirectives 0x00589110) - the game's own
// (0), the game's, timed per file (1, with Tile::ParseFile 0x0058DBD0 as the open's whole), a cache of the stripped bytes and
// a fast include scan (2), or the game's own with the cache's and the scan's answers compared (3). Entry detours.

#include "ShadowTimeInfo.h"

#include <cstring>
#include <string>

namespace obng::plugin {

namespace menu_file_cache {

// The game takes ownership of both heap blocks only after a successful copy.
struct Storage {
	UInt32 size;
	char* bytes;
};

inline const char* TextOf(const Storage* result) { return result != nullptr ? result->bytes : nullptr; }
inline UInt32 SizeOf(const Storage* result) { return TextOf(result) != nullptr ? result->size : 0; }

template <class Allocate, class Release>
Storage* Copy(const std::string& text, Allocate alloc, Release release) {
	Storage* const storage = static_cast<Storage*>(alloc(sizeof(Storage)));
	if (storage == nullptr) {
		return nullptr;
	}
	const auto size = static_cast<UInt32>(text.size());  // bounded by Cache::Store
	char* const bytes = static_cast<char*>(alloc(size + 1));
	if (bytes == nullptr) {
		release(storage);
		return nullptr;
	}
	std::memcpy(bytes, text.data(), size);
	bytes[size] = '\0';
	storage->size = size;
	storage->bytes = bytes;
	return storage;
}

}  // namespace menu_file_cache

void InstallMenuFileCache(const char* iniPath, LogFn log);
void LogMenuFileCacheSummary();

}  // namespace obng::plugin
