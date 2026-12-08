#include "MenuFileCache.h"

#include <windows.h>

#include <cstring>
#include <string>

#include "MenuFileCacheLogic.h"
#include "Types.h"

namespace obng::plugin {

namespace {

namespace mfc = obng::plugin::menu_file_cache;

// Read 2026-12-07 (Oblivion.exe.Backup, md5 cdd2f0c5...), tes4decomp Oblivion/Interface/Menu.cpp:380 and Tile.cpp:410, :2388.
// 0x00585220 Menu::GetXML(name, abAdd): __cdecl, RET: push esi; push edi; mov edi,[esp+0Ch]. Returns an XMLStorage {size, bytes}
// (8 bytes from the game's heap 0x00401F00, the bytes too); every caller deletes both with 0x00401F20.
constexpr UInt32 kGetXml = 0x00585220;
constexpr UInt8 kGetXmlBytes[] = {0x56, 0x57, 0x8B, 0x7C, 0x24, 0x0C};
// Behind them, for an entry another plugin holds (AveSithisEngineFixes 1.3.0's sub_585220Hook turns '/' into '\\' in the
// name and calls on, a Detours hook that displaces these six bytes; read 2026-12-08): 0x00585226 push 0x00A3207C, and
// what takes the entry back: pop edi; pop esi.
constexpr UInt8 kGetXmlNext[] = {0x68, 0x7C, 0x20, 0xA3, 0x00};
constexpr UInt8 kGetXmlUndo[] = {0x5F, 0x5E};
constexpr BehindEntry kGetXmlBehind = {kGetXmlNext, sizeof(kGetXmlNext), kGetXmlUndo, sizeof(kGetXmlUndo)};
// 0x00589110 Tile::AddIncludeDirectives(storage, abDelete): __cdecl, RET: sub esp,238h.
constexpr UInt32 kAddIncludes = 0x00589110;
constexpr UInt8 kAddIncludesBytes[] = {0x81, 0xEC, 0x38, 0x02, 0x00, 0x00};
// 0x0058DBD0 Tile::ParseFile(name, data, size): __cdecl, RET; its SEH prologue: push -1; push 0x009BF93E.
constexpr UInt32 kParseFile = 0x0058DBD0;
constexpr UInt8 kParseFileBytes[] = {0x6A, 0xFF, 0x68, 0x3E, 0xF9, 0x9B, 0x00};
constexpr UInt32 kAlloc = 0x00401F00;  // __cdecl(size) -> the game's heap block
constexpr unsigned kMaxLines = 20;

struct Storage {
	UInt32 size;
	char* bytes;
};

using GetXmlFn = Storage*(__cdecl*)(const char* name, UInt32 add);
using IncludesFn = Storage*(__cdecl*)(Storage* storage, UInt32 remove);
using ParseFn = void*(__cdecl*)(const char* name, char* data, UInt32 size);
using AllocFn = void*(__cdecl*)(UInt32 size);

GetXmlFn g_getXml = nullptr;
IncludesFn g_includes = nullptr;
ParseFn g_parse = nullptr;
mfc::Mode g_mode = mfc::Mode::kOff;
mfc::Cache g_cache;
mfc::Observer g_observer;
SRWLOCK g_lock = SRWLOCK_INIT;  // the cache, the observer and their counts
LogFn g_log = nullptr;
bool g_installed = false;
double g_ticksPerMs = 0.0;
unsigned g_lines = 0;
std::string g_parsing;  // the file ParseFile is on (observe), for the include scan's line
UInt64 g_lastActivity = 0;

struct Lock {
	Lock() { AcquireSRWLockExclusive(&g_lock); }
	~Lock() { ReleaseSRWLockExclusive(&g_lock); }
};

UInt64 Now() {
	LARGE_INTEGER t;
	QueryPerformanceCounter(&t);
	return static_cast<UInt64>(t.QuadPart);
}

// The loose file's size and write time as the file finder would meet it (the path is the game's, relative to its folder).
mfc::Stamp StampOf(const char* path) {
	WIN32_FILE_ATTRIBUTE_DATA data;
	mfc::Stamp stamp;
	if (path != nullptr && GetFileAttributesExA(path, GetFileExInfoStandard, &data) != 0 && (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
		stamp.exists = true;
		stamp.size = (static_cast<UInt64>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
		stamp.writeTime = (static_cast<UInt64>(data.ftLastWriteTime.dwHighDateTime) << 32) | data.ftLastWriteTime.dwLowDateTime;
	}
	return stamp;
}

// A copy of the kept bytes the game may delete as its own: the storage and the bytes from its heap, the bytes ended by a 0.
Storage* Copy(const mfc::Entry& entry) {
	const AllocFn alloc = reinterpret_cast<AllocFn>(kAlloc);
	Storage* const storage = static_cast<Storage*>(alloc(sizeof(Storage)));
	if (storage == nullptr) {
		return nullptr;
	}
	char* const bytes = static_cast<char*>(alloc(static_cast<UInt32>(entry.bytes.size()) + 1));
	if (bytes == nullptr) {
		return nullptr;  // the storage block is left to the heap: a failed allocation is the game's problem next
	}
	std::memcpy(bytes, entry.bytes.data(), entry.bytes.size());
	bytes[entry.bytes.size()] = '\0';
	storage->size = static_cast<UInt32>(entry.bytes.size());
	storage->bytes = bytes;
	return storage;
}

void Line(const char* what, const std::string& key, UInt32 gameBytes) {
	if (g_lines < kMaxLines) {
		++g_lines;
		g_log("Route: menu file cache - %s: %s (the game's text is %u bytes)", what, key.empty() ? "(file not named in this mode)" : key.c_str(), gameBytes);
	}
}

Storage* __cdecl GetXmlReplacement(const char* name, UInt32 add) {
	if ((add & 0xFF) != 0 || name == nullptr) {
		return g_getXml(name, add);  // the game's own hash is to be filled: never ours
	}
	const std::string key = mfc::KeyOf(name);
	if (g_mode == mfc::Mode::kObserve) {
		const UInt64 from = Now();
		Storage* const result = g_getXml(name, add);
		const UInt64 took = Now() - from;
		Lock lock;
		g_observer.Note(mfc::Kind::kRead, key.c_str(), took, result != nullptr ? result->size : 0);
		return result;
	}
	const mfc::Stamp stamp = StampOf(name);  // before the read: a file that changes meanwhile shows as stale at the next look
	mfc::ReadAction action;
	{
		Lock lock;
		const mfc::Entry* kept = nullptr;
		const mfc::Lookup lookup = g_cache.Find(key, stamp, &kept);
		action = mfc::DecideRead(g_mode, false, lookup);
		if (action == mfc::ReadAction::kServe) {
			Storage* const copy = Copy(*kept);
			if (copy != nullptr) {
				mfc::Counts& c = g_cache.Mutable();
				++c.served;
				c.servedBytes += copy->size;
				return copy;
			}
			action = mfc::ReadAction::kReadAndStore;  // no memory for the copy: the game's read
		}
	}
	Storage* const result = g_getXml(name, add);
	if (result == nullptr || result->bytes == nullptr) {
		return result;  // the game's error path: nothing to keep
	}
	Lock lock;
	mfc::Counts& c = g_cache.Mutable();
	++c.reads;
	if (action == mfc::ReadAction::kReadAndCompare) {
		++c.compared;
		if (g_cache.Equals(key, result->bytes, result->size)) {
			return result;
		}
		++c.mismatches;
		Line("the kept bytes differ from the game's read", key, result->size);
	}
	g_cache.Store(key, result->bytes, result->size, stamp);
	return result;
}

Storage* __cdecl IncludesReplacement(Storage* storage, UInt32 remove) {
	if (storage == nullptr) {
		return g_includes(storage, remove);
	}
	const bool found = mfc::HasInclude(reinterpret_cast<const std::uint8_t*>(storage->bytes), static_cast<int>(storage->size) > 0 ? storage->size : 0);
	const mfc::IncludeAction action = mfc::DecideInclude(g_mode, found);
	if (action == mfc::IncludeAction::kReturnInput) {
		Lock lock;
		++g_cache.Mutable().includeSkipped;
		return storage;
	}
	const UInt64 from = Now();
	Storage* const result = g_includes(storage, remove);
	const UInt64 took = Now() - from;
	Lock lock;
	mfc::Counts& c = g_cache.Mutable();
	++c.includeCalled;
	if (action == mfc::IncludeAction::kCallTimed) {
		g_observer.Note(mfc::Kind::kInclude, g_parsing.c_str(), took, 0);
	} else if (action == mfc::IncludeAction::kCallAndCompare && !mfc::IncludeAgrees(found, result != storage)) {
		++c.includeDisagreed;
		Line(found ? "the scan found an include, the game's function returned its input" : "the scan found none, the game's function made a new text",
		     g_parsing, storage->size);
	}
	return result;
}

void* __cdecl ParseReplacement(const char* name, char* data, UInt32 size) {
	std::string key = mfc::KeyOf(name);
	const UInt64 from = Now();
	{
		Lock lock;
		g_parsing = key;
	}
	void* const result = g_parse(name, data, size);
	const UInt64 took = Now() - from;
	Lock lock;
	g_observer.Note(mfc::Kind::kParse, key.c_str(), took, 0);
	return result;
}

}  // namespace

void InstallMenuFileCache(const char* iniPath, LogFn log) {
	const mfc::Mode mode = iniPath != nullptr ? mfc::ModeFromIni(static_cast<int>(GetPrivateProfileIntA("Route", "MenuFileCache", 0, iniPath))) : mfc::Mode::kOff;
	if (g_installed || mode == mfc::Mode::kOff) {
		return;
	}
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	g_mode = mode;
	g_log = log;
	const bool read = InstallEntryDetourBehind("Menu::GetXML 0x00585220", kGetXml, kGetXmlBytes, sizeof(kGetXmlBytes), kGetXmlBehind,
	                                           reinterpret_cast<const void*>(&GetXmlReplacement), reinterpret_cast<void**>(&g_getXml), log, DetourRole::Route);
	if (!read) {
		return;
	}
	g_installed = true;  // the read is in; the include scan and the observe's open are each their own
	if (!InstallEntryDetour("Tile::AddIncludeDirectives 0x00589110", kAddIncludes, kAddIncludesBytes, sizeof(kAddIncludesBytes),
	                        reinterpret_cast<const void*>(&IncludesReplacement), reinterpret_cast<void**>(&g_includes), log, DetourRole::Route)) {
		log("Route: menu file cache - the include scan was not taken over; the game's own scan runs");
	}
	if (mode == mfc::Mode::kObserve &&
	    !InstallEntryDetour("Tile::ParseFile 0x0058DBD0", kParseFile, kParseFileBytes, sizeof(kParseFileBytes), reinterpret_cast<const void*>(&ParseReplacement),
	                        reinterpret_cast<void**>(&g_parse), log, DetourRole::Route)) {
		log("Route: menu file cache - ParseFile was not taken over; the opens are not timed as a whole");
	}
	log("Route: menu file cache (%s) - the menu XML's read and strip (0x00585220) and include scan (0x00589110)%s", mfc::ModeName(mode),
	    mode == mfc::Mode::kOn ? " from a cache and a fast scan" : mode == mfc::Mode::kCheck ? " compared with a cache and a fast scan" : ", timed per file");
}

void LogMenuFileCacheSummary() {
	if (!g_installed || g_log == nullptr) {
		return;
	}
	char line[900];
	Lock lock;
	if (g_mode == mfc::Mode::kObserve) {
		if (g_observer.Sum().parses == 0 && g_observer.Sum().reads == 0) {
			return;
		}
		mfc::FormatObserve(g_observer, g_ticksPerMs, line, sizeof(line));
		g_observer.Reset();
		g_log("%s", line);
		return;
	}
	const mfc::Counts& c = g_cache.Totals();
	const UInt64 activity = c.served + c.reads + c.includeSkipped + c.includeCalled;
	if (activity == g_lastActivity) {
		return;
	}
	g_lastActivity = activity;
	mfc::FormatRoute(c, g_mode, c.bytes, static_cast<int>(c.entries), line, sizeof(line));
	g_log("%s (since the start)", line);
}

}  // namespace obng::plugin
