#pragma once
// [Route] PluginFlushSkip: where a loaded 32-bit module keeps the address of a function it imports.
//
// Why (measured 2026-12-09, the flight round the Imperial City, runs 20261209-174214 / -174605 / -174957 with
// [Probe] HitchWatch): the stutter at 88.9 s is the main thread waiting 15 to 20 ms for the game's save game lock
// (TESSaveLoadGame::SaveGameCriticalSection 0x00B33B80, taken in TESSaveLoadGame::UnloadForm 0x00463A90 while a
// cell is unloaded). In every sample of that wait (12 of 12) the lock's holder stood in FlushFileBuffers
// (NtFlushBuffersFile), called by another OBSE plugin (Modern Engine Fixes 29) that writes a line to its log and
// has the file written through to the disk each time - inside the game's load and save paths, under the game's
// locks. OBVR's own log does the same on the main thread (two samples). A flush to the disk takes milliseconds
// (here 15 and more on btrfs); what it buys is a log that survives a power cut, not a crash of the game - the
// lines are in the system's file cache after the write either way.
//
// The route answers those flushes at once: each OBSE plugin's import of kernel32's FlushFileBuffers is pointed at
// a function that returns success. The data reaches the disk when the system writes it. Class C (a different
// thing on purpose: no wait for the disk); 1 measures only (the real flush, timed).
//
// This header: the import table's walk over a module's image in memory, plain values, bounds checked (a test
// hands it an image it builds). PE32 only - the game and its plugins are 32-bit; a 64-bit host would have no such
// plugins to patch.

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace obng::engine::io::import_slot {

constexpr std::uint32_t kNotFound = 0;

inline bool ReadAt(const std::uint8_t* image, std::size_t size, std::size_t at, void* out, std::size_t length) {
	if (at > size || length > size - at) {
		return false;
	}
	std::memcpy(out, image + at, length);
	return true;
}

inline char Lower(char c) {
	return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

// Whether the text at `at` (ended by a zero inside the image) is `name`; the case ignored when asked.
inline bool NameIs(const std::uint8_t* image, std::size_t size, std::size_t at, const char* name, bool ignoreCase) {
	for (std::size_t i = 0;; ++i) {
		if (at + i >= size) {
			return false;
		}
		const char have = static_cast<char>(image[at + i]);
		const char want = name[i];
		if ((ignoreCase ? Lower(have) : have) != (ignoreCase ? Lower(want) : want)) {
			return false;
		}
		if (want == '\0') {
			return true;
		}
	}
}

// The offset in the image (an RVA: the module is mapped) of the dword that holds the address of `function`
// imported by name from `dll`; kNotFound when the image is not a PE32 one, has no such import, imports it by
// number only, or a table runs out of the image.
inline std::uint32_t FindImportSlot(const std::uint8_t* image, std::size_t size, const char* dll, const char* function) {
	std::uint16_t mz = 0, magic = 0;
	std::uint32_t pe = 0, signature = 0, directories = 0, imports = 0;
	if (!ReadAt(image, size, 0, &mz, 2) || mz != 0x5A4D || !ReadAt(image, size, 0x3C, &pe, 4) || !ReadAt(image, size, pe, &signature, 4)
	    || signature != 0x00004550 || !ReadAt(image, size, pe + 24, &magic, 2) || magic != 0x010B
	    || !ReadAt(image, size, pe + 24 + 92, &directories, 4) || directories < 2 || !ReadAt(image, size, pe + 24 + 96 + 8, &imports, 4) || imports == 0) {
		return kNotFound;
	}
	for (std::uint32_t d = 0; d < 4096; ++d) {
		// IMAGE_IMPORT_DESCRIPTOR: the lookup table, a time stamp, a forwarder chain, the name, the address table.
		std::uint32_t entry[5];
		if (!ReadAt(image, size, imports + 20u * d, entry, sizeof(entry)) || (entry[3] == 0 && entry[4] == 0)) {
			return kNotFound;
		}
		if (!NameIs(image, size, entry[3], dll, true)) {
			continue;
		}
		const std::uint32_t lookup = entry[0] != 0 ? entry[0] : entry[4];  // no lookup table: the address table holds the names until bound
		for (std::uint32_t i = 0; i < 65536; ++i) {
			std::uint32_t thunk = 0;
			if (!ReadAt(image, size, lookup + 4u * i, &thunk, 4) || thunk == 0) {
				break;
			}
			if ((thunk & 0x80000000u) == 0 && NameIs(image, size, thunk + 2u, function, false)) {  // past the hint
				return entry[4] + 4u * i;
			}
		}
	}
	return kNotFound;
}

// Whether a module's path is an OBSE plugin's: in a folder ...\obse\plugins\, the case ignored.
inline bool IsObsePluginPath(const char* path) {
	static const char kFolder[] = "\\obse\\plugins\\";
	for (const char* at = path; *at != '\0'; ++at) {
		std::size_t i = 0;
		while (kFolder[i] != '\0' && Lower(at[i] == '/' ? '\\' : at[i]) == kFolder[i]) {
			++i;
		}
		if (kFolder[i] == '\0') {
			return true;
		}
	}
	return false;
}

enum class Mode : std::uint8_t { Off, Measure, Skip };

constexpr Mode ModeOf(int key) {
	return key == 1 ? Mode::Measure : key == 2 ? Mode::Skip : Mode::Off;
}

}  // namespace obng::engine::io::import_slot
