#include "GrassTerrain.h"

#include <windows.h>
#include <xmmintrin.h>
#include <atomic>
#include <cstring>

#include "CodeWriter.h"
#include "Memory.h"
#include "engine/render/GrassTerrain.h"

namespace obng::plugin {
namespace {
namespace gt = engine::render::grass_terrain;
using gt::Pair;
using gt::Point;
using gt::Sample;

// Steam 1.2.0416 disassembly at the grass calls and at TES::GetLandHeight,
// checked against TESTerrainLODManager.cpp, TES.cpp and TESLand.cpp.
constexpr UInt32 kSite = 0x004EAC9E;
constexpr UInt32 kCoord = 0x004C3030, kWorldHeight = 0x00440590, kWorld = 0x00B333A0;
constexpr UInt32 kHeight = 0x004C44C0, kVertex = 0x004C1DD0;
constexpr UInt8 kOriginal[] = {
	0xe8, 0x8d, 0x83, 0xfd, 0xff, 0x8a, 0xd8, 0x8d, 0x44, 0x24, 0x2c, 0x50, 0x8d, 0x4c,
	0x24, 0x34, 0x51, 0x8b, 0x0d, 0xa0, 0x33, 0xb3, 0x00, 0xe8, 0xd6, 0x58, 0xf5, 0xff
};

struct World { UInt8 pad[0x30]; UInt32 last; };
struct Cell {
	UInt8 prefix[8];
	UInt32 flags;
	UInt8 pad[24], cellFlags, unused, state, rest[21];
	UInt32 xy, land;
};
struct Land { UInt8 pad[0x24]; UInt32 loaded; };
struct Data { UInt32 mesh, vertices; UInt8 pad[0x90]; Pair xy; };
static_assert(offsetof(World, last) == 0x30 && offsetof(Land, loaded) == 0x24);
static_assert(offsetof(Cell, flags) == 8 && offsetof(Cell, cellFlags) == 0x24 && offsetof(Cell, state) == 0x26);
static_assert(offsetof(Cell, xy) == 0x3c && offsetof(Cell, land) == 0x40);
static_assert(offsetof(Data, vertices) == 4 && offsetof(Data, xy) == 0x98 && sizeof(Data) == 0xa0);

using Coord = bool(__thiscall*)(UInt32, Sample*, const Point*, bool);
using WorldHeight = bool(__thiscall*)(UInt32, const Point*, float*);
using Height = bool(__thiscall*)(UInt32, const Sample*, float*);
using Vertex = void(__thiscall*)(UInt32, gt::Index, gt::Index, Point*);

LogFn g_log = nullptr;
bool g_compare = false;
std::atomic<UInt32> g_prepared{}, g_original{}, g_coordDiff{}, g_heightDiff{};

bool Prepare(UInt32 world, UInt32 land, const Point& pos, Sample& sample) {
	// 0x0044061B..0x00440670: a cell miss writes TES+30. Leave those writes
	// and GetLand's lazy construction to the game, including cross-cell blades.
	const auto* cell = reinterpret_cast<const Cell*>(reinterpret_cast<const World*>(world)->last);
	if (!cell || !cell->xy || cell->land != land) return false;
	const auto* data = reinterpret_cast<const Data*>(reinterpret_cast<const Land*>(land)->loaded);
	if (!data || (!data->vertices && !data->mesh)) return false;
	const Pair xy = data->xy;
	if (!gt::SameLand(land, cell->land, xy, *reinterpret_cast<const Pair*>(cell->xy),
	                  cell->flags, cell->cellFlags, cell->state)) return false;
	UInt16 control = 0;
	__asm fnstcw control
	if (!gt::Supported(xy, control, _mm_getcsr())) return false;
	return gt::Resolve(xy, {pos.x, pos.y}, sample, [land](gt::Index block, gt::Index index) {
		Point p;
		reinterpret_cast<Vertex>(kVertex)(land, block, index, &p);
		return p;
	});
}

bool Original(UInt32 world, UInt32 land, const Point* pos, Sample* sample, bool force, float* height) {
	const bool local = reinterpret_cast<Coord>(kCoord)(land, sample, pos, force);
	reinterpret_cast<WorldHeight>(kWorldHeight)(world, pos, height);
	return local;
}

// ECX is LAND. EDX supplies the height destination. The three original
// arguments and twelve-byte stack cleanup match the replaced thiscall.
bool __fastcall Terrain(UInt32 land, float* height, Sample* out, const Point* pos, bool force) {
	const UInt32 world = *reinterpret_cast<const UInt32*>(kWorld);
	// Refused points must leave even the unused fields of a failed query untouched.
	Sample candidate;
	if (force || !world || !land || !Prepare(world, land, *pos, candidate)) {
		g_original.fetch_add(1, std::memory_order_relaxed);
		return Original(world, land, pos, out, force, height);
	}
	g_prepared.fetch_add(1, std::memory_order_relaxed);
	// The engine's interpolation reads the same triangle that feeds normals
	// and colour. It never needs a second nearest-vertex search.
	float predicted = 0;
	reinterpret_cast<Height>(kHeight)(land, &candidate, &predicted);
	if (!g_compare) {
		std::memcpy(out, &candidate, gt::kWritten);
		*height = predicted;
		return true;
	}
	const bool local = Original(world, land, pos, out, force, height);
	if (!local || std::memcmp(&candidate, out, gt::kWritten)) ++g_coordDiff;
	if (std::memcmp(&predicted, height, sizeof(predicted))) ++g_heightDiff;
	return local;
}

bool Compatible() {
	constexpr UInt8 arguments[] = {0x8b,0x4d,0x14,0x8d,0x94,0x24,0xac,0,0,0,0x52};
	constexpr UInt8 coord[] = {0x83,0xec,0x3c,0x53,0x8b,0xd9};
	constexpr UInt8 height[] = {0x83,0xec,8,0x53,0x55};
	constexpr UInt8 vertex[] = {0x8b,0x41,0x24,0x83,0xec,0x0c};
	constexpr UInt8 interpolate[] = {0x83,0xec,0x28,0x53,0x56};
	return Verify(kSite, kOriginal, sizeof(kOriginal)) && Verify(0x004EAC93, arguments, sizeof(arguments)) &&
	       Verify(kCoord, coord, sizeof(coord)) && Verify(kWorldHeight, height, sizeof(height)) &&
	       Verify(kVertex, vertex, sizeof(vertex)) && Verify(kHeight, interpolate, sizeof(interpolate));
}

bool Patch() {
	UInt8 code[sizeof(kOriginal)];
	CodeWriter w(code, sizeof(code), kSite);
	// The original height slot is [esp+2C] after GetCoordData pops 12 bytes.
	constexpr UInt8 dest[] = {0x8d,0x54,0x24,0x38};  // lea edx,[esp+38]
	constexpr UInt8 result[] = {0x8a,0xd8};          // mov bl,al
	w.Bytes(dest, sizeof(dest));
	w.CallRelative(reinterpret_cast<UInt32>(&Terrain));
	w.Bytes(result, sizeof(result));
	w.JumpRelative(kSite + sizeof(code));
	w.Nop(sizeof(code) - w.Size());
	return !w.Overflowed() && w.Size() == sizeof(code) && SafeWrite(kSite, code, sizeof(code));
}
}  // namespace

void InstallGrassTerrain(const char* iniPath, LogFn log) {
	if (!iniPath || g_log) return;
	const auto mode = GetPrivateProfileIntA("Route", "GrassTerrain", 0, iniPath);
	if (!mode) return;
	if ((mode != 1 && mode != 2) || !Compatible()) {
		log("GrassTerrain: off, unsupported mode or changed terrain queries");
		return;
	}
	g_compare = mode == 1;
	if (!Patch()) {
		log("GrassTerrain: off, could not redirect grass terrain queries");
		return;
	}
	g_log = log;
	log("GrassTerrain: %s", g_compare ? "compare" : "prepared triangles");
}

void LogGrassTerrainSummary() {
	if (!g_log) return;
	if (g_compare)
		g_log("GrassTerrain: compared %u, original %u, coordinate mismatches %u, height mismatches %u",
		      g_prepared.load(), g_original.load(), g_coordDiff.load(), g_heightDiff.load());
	else
		g_log("GrassTerrain: served %u, original %u", g_prepared.load(), g_original.load());
}
}  // namespace obng::plugin
