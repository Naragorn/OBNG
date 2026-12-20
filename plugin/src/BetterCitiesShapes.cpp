#include "BetterCitiesShapes.h"

#include <windows.h>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <fstream>

#include "DdsFiles.h"
#include "Memory.h"
#include "engine/io/NifMerge.h"
#include "engine/io/ShapeIndex.h"

namespace obng::plugin {
namespace {
namespace shapes = engine::shapes;
namespace nif = engine::nif;
// 1.2.0416, BSStream.cpp:148 and 0x006F99AB..0x006F99E3. This call runs
// after file selection and path setup. BSStream alone destroys the file.
constexpr UInt32 kCall = 0x006F99D4, kLoadStream = 0x007120F0;
constexpr UInt8 kExpected[] = {0xe8, 0x17, 0x87, 0x01, 0x00};
// NiStream.cpp:313 and 0x00712097..BE. The engine's buffer overload
// creates a non-owning NiMemStream and calls the same stream loader.
constexpr UInt32 kLoadMemory = 0x00712070;
constexpr UInt8 kMemoryStart[] = {0x6a, 0xff, 0x68, 0x78, 0x9b, 0x9c, 0x00};
// Archive.cpp:321,2082, BSFile.h and instructions at 0x0042D57C,
// 0x0042D5A0..0x0042D62B, 0x0042C3E8..0x0042C498. No compressed files.
constexpr UInt32 kArchiveFile = 0x00A35DE4, kReadAt = 0x0042C3E0;
constexpr UInt8 kReadStart[] = {0x53, 0x8b, 0x5c, 0x24, 0x10, 0x56, 0x8b, 0xf1};
struct File {
	UInt32 vtable;
	UInt8 binary[8];
	UInt32 capacity, buffered, cursor, buffer;
	UInt8 pad[0x12c];
	UInt32 position, aux, size, archive, offset;
};
static_assert(offsetof(File, buffered) == 0x10 && offsetof(File, buffer) == 0x18);
static_assert(offsetof(File, position) == 0x148 && offsetof(File, size) == 0x150);
static_assert(offsetof(File, offset) == 0x158 && sizeof(File) == 0x15c);
using ReadAt = UInt32(__thiscall*)(File*, void*, UInt32, SInt32);
using Load = bool(__thiscall*)(void*, File*);
using LoadMemory = bool(__thiscall*)(void*, void*, SInt32);
const auto original = reinterpret_cast<Load>(kLoadStream);
LogFn g_log = nullptr;
shapes::Index g_index;
bool g_trace = false, g_merge = false;
std::atomic<unsigned> g_matches{}, g_misses{}, g_errors{};
std::atomic<unsigned> g_merged{}, g_removed{}, g_retries{};

bool ReadIndex(const char* ini) {
	try {
		auto path = std::filesystem::path(ini).parent_path() / "OBNG-BetterCities.lst";
		std::ifstream f(path, std::ios::binary | std::ios::ate);
		const auto length = f.tellg();
		if (length <= 0 || length > shapes::MaxIndex) return false;
		std::string data(static_cast<std::size_t>(length), '\0');
		return f.seekg(0).read(data.data(), static_cast<std::streamsize>(data.size())) && g_index.Parse(data);
	} catch (...) {
		return false;
	}
}

// ArchiveFile::ReadFromArchive reads at an offset under the archive's lock.
// It does not consume this file's cursor. Reuse an already complete buffer.
nif::View Source(File* file, nif::Bytes& scratch) {
	if (file->buffer && !file->cursor && file->buffered == file->size && file->buffered <= file->capacity) {
		return {reinterpret_cast<const std::uint8_t*>(file->buffer), file->size};
	}
	scratch.resize(file->size);
	const auto length = reinterpret_cast<ReadAt>(kReadAt)(file, scratch.data(), file->size, 0);
	return length == file->size ? nif::View(scratch) : nif::View{};
}

nif::MergedModel Prepare(File* file, const shapes::Digest& expected) {
	nif::Bytes scratch;
	auto bytes = Source(file, scratch);
	if (bytes.empty() || mips::Hash(bytes) != expected) {
		++g_misses;
		return {};
	}
	++g_matches;
	return g_merge ? nif::Merge(bytes) : nif::MergedModel{};
}

bool __fastcall LoadModel(void* stream, void*, File* file) {
	if (!file || file->vtable != kArchiveFile || file->position || !file->archive) return original(stream, file);
	const auto* expected = g_index.Find(file->offset, file->size);
	if (!expected) return original(stream, file);
	LARGE_INTEGER start{}, prepared{};
	if (g_trace) QueryPerformanceCounter(&start);
	nif::MergedModel model;
	try {
		model = Prepare(file, *expected);
	} catch (...) {
		++g_errors;
		return original(stream, file);
	}
	if (g_trace) QueryPerformanceCounter(&prepared);
	using nif::merge::Result;
	auto loadCopy = [&] {
		return reinterpret_cast<LoadMemory>(kLoadMemory)(stream, model.bytes.data(), static_cast<SInt32>(model.bytes.size()));
	};
	auto result = nif::merge::Submit(!model.bytes.empty(), loadCopy, [&] { return original(stream, file); });
	if (result == Result::Merged) {
		++g_merged;
		g_removed += model.removed;
	} else if (result == Result::Retry) ++g_retries;
	else if (result == Result::Failed) ++g_errors;
	if (g_trace) {
		LARGE_INTEGER tick;
		QueryPerformanceCounter(&tick);
		g_log("BCShapes: tick %lld offset %u bytes %u ok %u removed %u groups %u prep_ticks %lld plan %s",
		      tick.QuadPart, file->offset, file->size, unsigned(result != Result::Failed),
		      result == Result::Merged ? model.removed : 0, model.groups, prepared.QuadPart - start.QuadPart, model.reason);
	}
	return result != Result::Failed;
}
}  // namespace

void InstallBetterCitiesShapes(const char* ini, LogFn log) {
	if (!ini || g_log) return;
	const auto mode = GetPrivateProfileIntA("Route", "BetterCitiesShapes", 0, ini);
	if (mode != 1 && mode != 2) return;
	if (!ReadIndex(ini) || !Verify(kCall, kExpected, sizeof(kExpected)) || !Verify(kReadAt, kReadStart, sizeof(kReadStart)) ||
	    !Verify(kLoadMemory, kMemoryStart, sizeof(kMemoryStart))) {
		log("BCShapes: missing or invalid index or unknown code, using originals");
		return;
	}
	g_log = log;
	g_merge = mode == 2;
	g_trace = GetPrivateProfileIntA("Probe", "BetterCitiesTrace", 0, ini) == 1;
	UInt8 patch[5] = {0xe8};
	const UInt32 relative = reinterpret_cast<UInt32>(&LoadModel) - (kCall + 5);
	std::memcpy(patch + 1, &relative, sizeof(relative));
	if (!SafeWrite(kCall, patch, sizeof(patch))) {
		log("BCShapes: hook unavailable, using originals");
		return;
	}
	log("BCShapes: %s on, %zu entries", g_merge ? "merge" : "audit", g_index.Size());
}

void LogBetterCitiesShapes() {
	if (!g_log) return;
	g_log("BCShapes: totals %u matched, %u refused, %u errors, %u merged, %u shapes removed, %u retries",
	      g_matches.load(), g_misses.load(), g_errors.load(), g_merged.load(), g_removed.load(), g_retries.load());
}
}  // namespace obng::plugin
