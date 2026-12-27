#include "MeshMerge.h"

#include <windows.h>
#include <atomic>
#include <cstring>
#include <string>
#include <string_view>

#include "CollisionTree.h"
#include "Memory.h"
#include "engine/io/NifScenery.h"
#include "engine/io/NifTidy.h"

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
struct Mode {
	UInt32 mode = 0;  // 0 off, 1 count only, 2 on
	bool On() const { return mode == 2; }
};
Mode g_merge, g_tidy, g_collision;
bool g_trace = false, g_trees = false;
ModelBytesKeeper g_keeper;
nif::scenery::Limits g_limits;
std::atomic<unsigned> g_seen{}, g_merged{}, g_removed{}, g_refused{}, g_retries{}, g_short{}, g_errors{};
std::atomic<unsigned> g_vertices{}, g_draws{}, g_lists{}, g_blocks{}, g_fixes{}, g_boxes{}, g_trees_wanted{}, g_points{}, g_tidied{};
std::atomic<long long> g_ticks{}, g_longest{};

void Count(const nif::tidy::Tidied& t) {
	g_tidied += !t.bytes.empty() || !std::strcmp(t.reason, "tidied");
	g_vertices += t.vertices; g_draws += t.draws; g_lists += t.shapes; g_blocks += t.blocks; g_fixes += t.fixes + t.collision.repaired;
	g_boxes += t.collision.boxes; g_trees_wanted += t.collision.trees; g_points += t.collision.points;
}

UInt32 Kind(const File* file) { return static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(file->vtable)); }

bool Known(const File* file) {
	const auto kind = Kind(file);
	return kind == kArchiveFile || kind == kCompressedFile || kind == kLooseFile;
}

bool LoadBytes(void* stream, const nif::Bytes& bytes) {
	return reinterpret_cast<LoadMemory>(kLoadMemory)(stream, bytes.data(), static_cast<SInt32>(bytes.size()));
}

// What a model becomes. Nothing in `bytes` when it stays as it is.
struct Prepared {
	nif::Bytes bytes;
	nif::MergedModel merged;
	nif::tidy::Tidied tidied;
};

struct Steps {
	bool merge = false;
	nif::tidy::Kind kind = nif::tidy::Kind::None;
	bool Tidy() const { return kind != nif::tidy::Kind::None; }
	nif::tidy::Options With(bool look, bool collision, bool trees) const {
		return {look, collision, trees, kind == nif::tidy::Kind::Distant, kind == nif::tidy::Kind::Bodies};
	}
};

Steps StepsFor(std::string_view name) {
	return {g_merge.mode && nif::scenery::PathAllowed(name), g_tidy.mode || g_collision.mode ? nif::tidy::KindOf(name) : nif::tidy::Kind::None};
}

Prepared Prepare(const nif::Bytes& bytes, const Steps& steps) {
	LARGE_INTEGER from, to;
	QueryPerformanceCounter(&from);
	Prepared out;
	if (steps.merge) {
		out.merged = nif::scenery::Merge(bytes, g_limits);
		if (g_merge.On()) out.bytes = std::move(out.merged.bytes);
	}
	if (steps.Tidy()) {
		// Off, a step is left out. Counting only, it runs on its own and is thrown away.
		const auto& input = out.bytes.empty() ? bytes : out.bytes;
		out.tidied = nif::tidy::Tidy(input, steps.With(g_tidy.On(), g_collision.On(), g_trees));
		if (!out.tidied.bytes.empty()) out.bytes = std::move(out.tidied.bytes);
		if (g_tidy.mode == 1 || g_collision.mode == 1) {
			auto counted = nif::tidy::Tidy(input, steps.With(g_tidy.mode == 1, g_collision.mode == 1, true));
			Count(counted);
		}
		Count(out.tidied);
	}
	QueryPerformanceCounter(&to);
	const auto took = to.QuadPart - from.QuadPart;
	g_ticks += took;
	for (auto seen = g_longest.load(); took > seen && !g_longest.compare_exchange_weak(seen, took);) {}
	return out;
}

bool __fastcall LoadModel(void* stream, void*, File* file) {
	if (!file || !Known(file)) return original(stream, file);
	const auto* name = static_cast<const char*>(stream) + kName;
	const std::string_view path{name, strnlen(name, kNameSize)};
	nif::Bytes bytes;
	Prepared model;
	Steps steps;
	bool keep = false;
	try {
		steps = StepsFor(path);
		keep = g_keeper.wants && g_keeper.wants(path);
		if (!steps.merge && !steps.Tidy() && !keep) return original(stream, file);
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
		model = Prepare(bytes, steps);
	} catch (...) {
		++g_errors;
		model = {};
	}
	if (model.merged.removed) ++g_merged;
	else if (steps.merge && std::strcmp(model.merged.reason, "unchanged")) ++g_refused;
	g_removed += model.merged.removed;
	const auto& t = model.tidied;
	if (g_trace && (model.merged.removed || !model.bytes.empty()))
		g_log("MeshMerge: %s, %u shapes fewer; %u draws, %u vertices, %u equal blocks, %u fixes, %u boxes, %u trees", name, model.merged.removed,
		      t.draws, t.vertices, t.blocks, t.fixes, t.collision.boxes, t.collision.trees);
	if (!model.bytes.empty()) {
		// A second load drops what the first one made (RemoveAllObjects in NiStream::LoadStream).
		const auto failed = CollisionTreesFailed();
		const bool loaded = LoadBytes(stream, model.bytes);
		if (loaded && CollisionTreesFailed() == failed) {
			if (keep) g_keeper.keep(path, model.bytes);
			return true;
		}
		++g_retries;
		g_log("MeshMerge: %s, %s, loading the original", name, loaded ? "a search tree came out empty" : "not loaded");
	}
	const bool loaded = LoadBytes(stream, bytes);
	if (loaded && keep) g_keeper.keep(path, bytes);
	return loaded;
}

bool Slot(UInt32 vtable, UInt32 slot, UInt32 target) {
	UInt8 bytes[4];
	std::memcpy(bytes, &target, sizeof(bytes));
	return Verify(vtable + 4 * slot, bytes, sizeof(bytes));
}
}  // namespace

bool InstallMeshMerge(const char* ini, LogFn log, ModelBytesKeeper keeper) {
	if (!ini || g_log) return false;
	const auto mode = [&](const char* key) {
		const auto n = GetPrivateProfileIntA("Route", key, 0, ini);
		return Mode{n == 1 || n == 2 ? static_cast<UInt32>(n) : 0};
	};
	g_merge = mode("MeshMerge");
	g_tidy = mode("MeshTidy");
	g_collision = mode("MeshCollision");
	if (!g_merge.mode && !g_tidy.mode && !g_collision.mode && !keeper.wants) return false;
	const bool known = Verify(kCall, kExpected, sizeof(kExpected)) && Verify(kLoadMemory, kMemoryStart, sizeof(kMemoryStart)) &&
	                   Slot(kArchiveFile, kSeekSlot, 0x0042C360) && Slot(kArchiveFile, kSizeSlot, 0x00430010) &&
	                   Slot(kLooseFile, kSeekSlot, 0x0042FF80) && Slot(kLooseFile, kSizeSlot, 0x00430010) &&
	                   Slot(kCompressedFile, kSizeSlot, 0x0042BB50);
	if (!known) {
		log("MeshMerge: unknown code or another plugin's hook, using originals");
		return false;
	}
	g_trace = GetPrivateProfileIntA("Probe", "MeshMergeTrace", 0, ini) == 1;
	g_limits.radius = GetPrivateProfileIntA("Route", "MeshMergeRadius", 512, ini);
	g_log = log;
	UInt8 patch[5] = {0xe8};
	const UInt32 relative = reinterpret_cast<UInt32>(&LoadModel) - (kCall + 5);
	std::memcpy(patch + 1, &relative, sizeof(relative));
	if (!SafeWrite(kCall, patch, sizeof(patch))) {
		g_log = nullptr;
		log("MeshMerge: hook unavailable, using originals");
		return false;
	}
	g_keeper = keeper;
	g_trees = g_collision.On() && InstallCollisionTree(log, GetPrivateProfileIntA("Probe", "MeshCollisionFail", 0, ini) == 1);
	log("MeshMerge: joining %u, tidying %u, collision %u (0 off, 1 counting, 2 on), radius %.0f", g_merge.mode, g_tidy.mode,
	    g_collision.mode, g_limits.radius);
	return true;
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
	g_log("MeshMerge: %u models tidied, %u draws and %u vertices fewer, %u meshes in a new order, %u equal blocks, %u fixes; "
	      "collision %u boxes, %u search trees, %u points fewer",
	      g_tidied.load(), g_draws.load(), g_vertices.load(), g_lists.load(), g_blocks.load(), g_fixes.load(), g_boxes.load(), g_trees_wanted.load(),
	      g_points.load());
	if (g_trees) LogCollisionTree(g_log);
}
}  // namespace obng::plugin
