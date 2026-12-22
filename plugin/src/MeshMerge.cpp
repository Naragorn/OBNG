#include "MeshMerge.h"

#include <windows.h>
#include <atomic>
#include <cstring>
#include <string>

#include "Memory.h"
#include "engine/io/NifScenery.h"

namespace obng::plugin {
namespace {
namespace nif = engine::nif;
// 1.2.0416, BSStream::Load 0x006F9980 (BSStream.cpp:148): every model, loose or
// from an archive, passes this one call after its file is chosen. BSStream alone
// destroys the file afterwards.
constexpr UInt32 kCall = 0x006F99D4, kLoadStream = 0x007120F0;
constexpr UInt8 kExpected[] = {0xe8, 0x17, 0x87, 0x01, 0x00};
// NiStream::Load(char*, SInt32): a non-owning NiMemStream, then the same loader.
constexpr UInt32 kLoadMemory = 0x00712070;
constexpr UInt8 kMemoryStart[] = {0x6a, 0xff, 0x68, 0x78, 0x9b, 0x9c, 0x00};
// NiStream::m_acFileName. Read at 0x006F99AA (lea edi, [ebx+0E0h], size 104h) and in NiStream.h.
constexpr UInt32 kName = 0xe0, kNameSize = 0x104;
// Constructors 0x0042D540, 0x0042D6D0 (stores at 0x0042D72B) and 0x004305A0; vtable slots from the EXE.
constexpr UInt32 kArchiveFile = 0x00A35DE4, kCompressedFile = 0x00A35E64, kLooseFile = 0x00A3636C;
constexpr UInt32 kSeekSlot = 3, kSizeSlot = 4;
constexpr UInt32 kMaxModel = 16 * 1024 * 1024;

struct File {
	const UInt32* vtable;
	// NiBinaryStream.h: the function NiStream itself reads through.
	UInt32(__cdecl* read)(File*, void*, UInt32, UInt32*, UInt32);
};
using Load = bool(__thiscall*)(void*, File*);
using LoadMemory = bool(__thiscall*)(void*, const void*, SInt32);
using GetSize = UInt32(__thiscall*)(File*);
using Seek = void(__thiscall*)(File*, SInt32, SInt32);
const auto original = reinterpret_cast<Load>(kLoadStream);

LogFn g_log = nullptr;
bool g_merge = false, g_trace = false;
nif::scenery::Limits g_limits;
std::atomic<unsigned> g_seen{}, g_merged{}, g_removed{}, g_refused{}, g_retries{}, g_short{}, g_errors{};
std::atomic<long long> g_ticks{}, g_longest{};

UInt32 Kind(const File* file) { return static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(file->vtable)); }

bool Known(const File* file) {
	const auto kind = Kind(file);
	return kind == kArchiveFile || kind == kCompressedFile || kind == kLooseFile;
}

bool LoadBytes(void* stream, const nif::Bytes& bytes) {
	return reinterpret_cast<LoadMemory>(kLoadMemory)(stream, bytes.data(), static_cast<SInt32>(bytes.size()));
}

nif::MergedModel Prepare(const nif::Bytes& bytes) {
	LARGE_INTEGER from, to;
	QueryPerformanceCounter(&from);
	auto model = nif::scenery::Merge(bytes, g_limits);
	QueryPerformanceCounter(&to);
	const auto took = to.QuadPart - from.QuadPart;
	g_ticks += took;
	for (auto seen = g_longest.load(); took > seen && !g_longest.compare_exchange_weak(seen, took);) {}
	return model;
}

bool __fastcall LoadModel(void* stream, void*, File* file) {
	if (!file || !Known(file)) return original(stream, file);
	const auto* name = static_cast<const char*>(stream) + kName;
	nif::Bytes bytes;
	nif::MergedModel model;
	try {
		if (!nif::scenery::PathAllowed({name, strnlen(name, kNameSize)})) return original(stream, file);
		const auto size = reinterpret_cast<GetSize>(file->vtable[kSizeSlot])(file);
		if (!size || size > kMaxModel) return original(stream, file);
		bytes.resize(size);
	} catch (...) {
		++g_errors;
		return original(stream, file);
	}
	// From here on the file is consumed. A compressed one cannot be rewound, so the bytes read stand in for it.
	UInt32 component = 1;
	const auto got = file->read(file, bytes.data(), static_cast<UInt32>(bytes.size()), &component, 1);
	if (got != bytes.size()) {
		++g_short;
		if (Kind(file) != kCompressedFile) {
			reinterpret_cast<Seek>(file->vtable[kSeekSlot])(file, 0, 0);
			return original(stream, file);
		}
		bytes.resize(got < bytes.size() ? got : bytes.size());
		return LoadBytes(stream, bytes);
	}
	++g_seen;
	try {
		model = Prepare(bytes);
	} catch (...) {
		++g_errors;
		model = {};
	}
	if (model.bytes.empty()) {
		if (std::strcmp(model.reason, "unchanged")) ++g_refused;
		return LoadBytes(stream, bytes);
	}
	if (g_trace) g_log("MeshMerge: %s, %u shapes fewer in %u groups", name, model.removed, model.groups);
	if (g_merge && !LoadBytes(stream, model.bytes)) {
		++g_retries;
		return LoadBytes(stream, bytes);
	}
	++g_merged;
	g_removed += model.removed;
	return g_merge || LoadBytes(stream, bytes);
}

bool Slot(UInt32 vtable, UInt32 slot, UInt32 target) {
	UInt8 bytes[4];
	std::memcpy(bytes, &target, sizeof(bytes));
	return Verify(vtable + 4 * slot, bytes, sizeof(bytes));
}
}  // namespace

void InstallMeshMerge(const char* ini, LogFn log) {
	if (!ini || g_log) return;
	const auto mode = GetPrivateProfileIntA("Route", "MeshMerge", 0, ini);
	if (mode != 1 && mode != 2) return;
	const bool known = Verify(kCall, kExpected, sizeof(kExpected)) && Verify(kLoadMemory, kMemoryStart, sizeof(kMemoryStart)) &&
	                   Slot(kArchiveFile, kSeekSlot, 0x0042C360) && Slot(kArchiveFile, kSizeSlot, 0x00430010) &&
	                   Slot(kLooseFile, kSeekSlot, 0x0042FF80) && Slot(kLooseFile, kSizeSlot, 0x00430010) &&
	                   Slot(kCompressedFile, kSizeSlot, 0x0042BB50);
	if (!known) {
		log("MeshMerge: unknown code or another plugin's hook, using originals");
		return;
	}
	g_merge = mode == 2;
	g_trace = GetPrivateProfileIntA("Probe", "MeshMergeTrace", 0, ini) == 1;
	g_limits.radius = GetPrivateProfileIntA("Route", "MeshMergeRadius", 512, ini);
	g_log = log;
	UInt8 patch[5] = {0xe8};
	const UInt32 relative = reinterpret_cast<UInt32>(&LoadModel) - (kCall + 5);
	std::memcpy(patch + 1, &relative, sizeof(relative));
	if (!SafeWrite(kCall, patch, sizeof(patch))) {
		g_log = nullptr;
		log("MeshMerge: hook unavailable, using originals");
		return;
	}
	log("MeshMerge: %s, radius %.0f", g_merge ? "on" : "counting only", g_limits.radius);
}

void LogMeshMerge() {
	if (!g_log) return;
	LARGE_INTEGER rate;
	QueryPerformanceFrequency(&rate);
	const auto ms = [&](long long ticks) { return 1000.0 * static_cast<double>(ticks) / static_cast<double>(rate.QuadPart); };
	g_log("MeshMerge: since the start %u models read, %u merged, %u shapes fewer, %u refused, %u retries, %u short reads, %u errors; "
	      "%.1f ms in all, longest %.2f ms",
	      g_seen.load(), g_merged.load(), g_removed.load(), g_refused.load(), g_retries.load(), g_short.load(), g_errors.load(),
	      ms(g_ticks.load()), ms(g_longest.load()));
}
}  // namespace obng::plugin
