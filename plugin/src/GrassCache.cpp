#include "GrassCache.h"

#include <windows.h>
#include <atomic>
#include <cstddef>
#include <cstring>
#include <new>

#include "CodeWriter.h"
#include "GrassCacheStorage.h"
#include "GrassTerrain.h"
#include "GrassSweep.h"
#include "GrassBound.h"
#include "GrassTrim.h"
#include "Memory.h"
#include "engine/render/GrassEmpty.h"

namespace obng::plugin {
namespace {

namespace gc = engine::render::grass_cache;
namespace empty = engine::render::grass_empty;

// Steam 1.2.0416, objdump and the two ends of each call in TESTerrainLODManager.
// Only these two callers change. The game's chunk index, pools and unloads stay in charge.
constexpr UInt32 kCreateSite = 0x004EB986, kCreate = 0x004EA8A0;
constexpr UInt32 kAddSite = 0x004EB0A6, kAdd = 0x007C4F50;
constexpr UInt8 kCreateBytes[] = {0xe8, 0x15, 0xef, 0xff, 0xff};
constexpr UInt8 kAddBytes[] = {0xe8, 0xa5, 0x9e, 0x2d, 0x00};
// 0x004EA96B and 0x004EB40C. 0x004EA9B8 and OBVR GrassSettings.h.
constexpr UInt32 kEvaluation = 0x00B35BF0, kMinimum = 0x00B09B20;

// Original 19 stack words (0x004EB98B). All handles are used only during this call.
struct Request {
	std::int32_t x, y;
	UInt32 quadrant, land, seed, origin, node;
	gc::Point camera;
	UInt32 param, density;
	float fade, end;
	UInt32 limit, rule;
	float water;
	UInt32 minSlope, maxSlope;
};
struct Parameters {
	UInt32 model, kind;
	float spacing, height, colour, wave, period;
	UInt8 lighting, uniform, slope, pad;
};
struct Land {
	UInt8 prefix[12];
	UInt32 form;
	UInt8 rest[12], flags;
};
static_assert(sizeof(Request) == 76 && offsetof(Request, param) == 40 && offsetof(Request, minSlope) == 68);
static_assert(sizeof(Parameters) == 32 && offsetof(Parameters, slope) == 30 && offsetof(Parameters, lighting) == 28);
static_assert(offsetof(Land, form) == 12 && offsetof(Land, flags) == 28);
using CreateFn = void(__cdecl*)(Request);
using AddFn = void(__cdecl*)(UInt32, std::int32_t, std::int32_t, UInt32, UInt32, const gc::Point*, const float*, UInt32);

grass_storage::Table* g_table = nullptr;
LogFn g_log = nullptr;
bool g_replay = false;
empty::Mode g_emptyMode = empty::Mode::Off;
std::atomic<UInt32> g_proven{}, g_mismatches{};
std::atomic<UInt32> g_requests{}, g_hits{}, g_kept{}, g_empty{}, g_rejected{}, g_changed{};
struct Pending {
	const Request& request;
	gc::Patch* patch;  // Null for a predicted empty submission in comparison mode.
	bool submitted;
};
thread_local Pending* g_pending = nullptr;

bool Identify(const Request& r, gc::Key& key) {
	if (!r.land || !r.param || !r.origin || !r.density || !r.node) return false;
	const auto& land = *reinterpret_cast<const Land*>(r.land);
	if (!(land.flags & 8)) return false;  // 0x004BF150, TESObjectLAND::IsLoaded
	const auto& p = *reinterpret_cast<const Parameters*>(r.param);
	key = {land.form, p.kind, r.seed, r.x, r.y, r.quadrant, *reinterpret_cast<const UInt32*>(kEvaluation),
	       *reinterpret_cast<const UInt32*>(kMinimum), *reinterpret_cast<const gc::Point*>(r.origin), p.spacing,
	       p.lighting, p.slope, r.rule, r.limit & 0xffff, r.water, r.minSlope & 255, r.maxSlope & 255, {}};
	// The caller passes the camera's Z. 0x004EAC88..8F zeros it before the terrain query.
	key.origin.z = 0;
	std::memcpy(&key.density, reinterpret_cast<const void*>(r.density), sizeof(key.density));
	return gc::Eligible(key);
}

void Record(Pending& pending, const gc::Point* positions, const float* colours, UInt32 count) {
	pending.submitted = true;
	if (!positions || !colours || !count || count > gc::kBlades) {
		++g_rejected;
		return;
	}
	auto& patch = *pending.patch;
	patch.count = count;
	std::memcpy(&patch.after, reinterpret_cast<const void*>(pending.request.density), sizeof(patch.after));
	std::memcpy(patch.positions, positions, count * sizeof(gc::Point));
	std::memcpy(patch.shades, colours, count * sizeof(float));
	if (patch.key.density != patch.after) ++g_changed;
	if (g_table->Keep(patch)) {
		++g_kept;
		grass_storage::Changed();
	} else {
		++g_rejected;
	}
}

void __cdecl Submit(UInt32 seed, std::int32_t x, std::int32_t y, UInt32 node, UInt32 param,
                    const gc::Point* positions, const float* colours, UInt32 count) {
	if (auto* capture = g_pending) {
		const auto& r = capture->request;
		if (!capture->patch) capture->submitted = true;
		else if (r.seed == seed && r.x == x && r.y == y && r.node == node && r.param == param)
			Record(*capture, positions, colours, count);
	}
	reinterpret_cast<AddFn>(kAdd)(seed, x, y, node, param, positions, colours, count);
}

bool EmptyGrid(const Request& r) {
	if (!r.density || !r.param || !r.land || !r.origin || !r.node) return false;
	if (!(reinterpret_cast<const Land*>(r.land)->flags & 8)) return false;
	gc::Density weights;
	std::memcpy(&weights, reinterpret_cast<const void*>(r.density), sizeof(weights));
	if (!empty::AllZero(weights)) return false;
	UInt16 control = 0;
	__asm fnstcw control
	return empty::Bounded(*reinterpret_cast<const UInt32*>(kEvaluation), *reinterpret_cast<const UInt32*>(kMinimum),
	                      reinterpret_cast<const Parameters*>(r.param)->spacing, control);
}

void CompareEmpty(const Request& r) {
	Pending pending{r, nullptr, false};
	g_pending = &pending;
	reinterpret_cast<CreateFn>(kCreate)(r);
	g_pending = nullptr;
	gc::Density after;
	std::memcpy(&after, reinterpret_cast<const void*>(r.density), sizeof(after));
	if (pending.submitted || !empty::AllZero(after)) ++g_mismatches;
}

void PlaceCached(const Request& request) {
	auto create = reinterpret_cast<CreateFn>(kCreate);
	gc::Patch patch;
	if (!Identify(request, patch.key)) {
		++g_rejected;
		create(request);
		return;
	}
	++g_requests;
	if (g_table->Find(patch.key, patch)) {
		++g_hits;
		if (!g_replay) {
			create(request);
			return;
		}
		// 0x004EA9DF scales the caller's density grid in place when spacing is capped.
		gc::Replay(patch, reinterpret_cast<float*>(request.density), [&](auto* positions, auto* shades, UInt32 count) {
			reinterpret_cast<AddFn>(kAdd)(request.seed, request.x, request.y, request.node, request.param, positions, shades, count);
		});
		return;
	}
	Pending pending{request, &patch, false};
	g_pending = &pending;
	create(request);
	g_pending = nullptr;
	if (!pending.submitted) ++g_empty;
}

void __cdecl Place(Request request) {
	if (auto* outer = g_pending) {
		g_pending = nullptr;
		reinterpret_cast<CreateFn>(kCreate)(request);
		g_pending = outer;
		return;
	}
	if (g_emptyMode != empty::Mode::Off && EmptyGrid(request)) {
		if (g_emptyMode == empty::Mode::Compare) CompareEmpty(request);
		g_proven.fetch_add(1, std::memory_order_relaxed);
		return;
	}
	if (g_table) PlaceCached(request);
	else reinterpret_cast<CreateFn>(kCreate)(request);
}

bool OriginalSampler() {
	// Steam 1.2.0416, CreateGrass entry, both nearest conversions and zero-chance branch.
	constexpr UInt8 entry[] = {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8};
	constexpr UInt8 indices[] = {0xdb, 0x5c, 0x24, 0x5c, 0xd9, 0x44, 0x24, 0x2c, 0xdb, 0x5c, 0x24, 0x54};
	constexpr UInt8 bypass[] = {0x0f, 0x84, 0x82, 0x04, 0x00, 0x00};
	return Verify(kCreate, entry, sizeof(entry)) && Verify(0x004EAAA7, indices, sizeof(indices)) &&
	       Verify(0x004EABC9, bypass, sizeof(bypass)) && *reinterpret_cast<const double*>(0x00A30E48) == 3.0;
}

bool Redirect(UInt32 site, UInt32 target) {
	UInt8 bytes[5];
	CodeWriter code(bytes, sizeof(bytes), site);
	code.CallRelative(target);
	return !code.Overflowed() && code.Size() == sizeof(bytes) && SafeWrite(site, bytes, sizeof(bytes));
}

}  // namespace

void InstallGrassCache(const char* iniPath, LogFn log) {
	InstallGrassTerrain(iniPath, log);
	InstallGrassBound(iniPath, log);
	grass_trim::Install(iniPath, log);
	if (!iniPath || g_log) return;
	const auto mode = GetPrivateProfileIntA("Route", "GrassCache", 0, iniPath);
	const bool cache = mode == 1 || mode == 2;
	const auto setting = GetPrivateProfileIntA("Route", "GrassEmpty", 0, iniPath);
	const auto skip = empty::Select(setting, mode == 1, setting && OriginalSampler());
	if (setting && skip == empty::Mode::Off) log("GrassEmpty: off, unsupported setting or changed sampler");
	if (!cache && skip == empty::Mode::Off) return;
	if (GetPrivateProfileIntA("Route", "GrassChunkIndex", 0, iniPath) != 0 ||
	    !Verify(kCreateSite, kCreateBytes, sizeof(kCreateBytes)) || !Verify(kAddSite, kAddBytes, sizeof(kAddBytes))) {
		log("GrassCache and GrassEmpty: off, conflicting grass route or changed placement calls");
		return;
	}
	auto* table = cache ? new (std::nothrow) grass_storage::Table : nullptr;
	if (cache && !table) {
		log("GrassCache and GrassEmpty: off, no table memory");
		return;
	}
	const bool observe = cache || skip == empty::Mode::Compare;
	if ((observe && !Redirect(kAddSite, reinterpret_cast<UInt32>(&Submit))) || !Redirect(kCreateSite, reinterpret_cast<UInt32>(&Place))) {
		if (observe && !Verify(kAddSite, kAddBytes, sizeof(kAddBytes)) && !SafeWrite(kAddSite, kAddBytes, sizeof(kAddBytes)))
			log("GrassCache: the submission call remains pass-through");
		delete table;
		log("GrassCache and GrassEmpty: off, could not redirect placement calls");
		return;
	}
	g_log = log;
	g_emptyMode = skip;
	if (skip != empty::Mode::Off) log("GrassEmpty: %s", skip == empty::Mode::Compare ? "compare" : "skip");
	if (!table) return;
	g_replay = mode == 2;
	grass_storage::Start(*table, iniPath, log);
	g_table = table;
	log("GrassCache: %s, %u patches, %u bytes", g_replay ? "replay" : "record only", table->capacity, UInt32(sizeof(*table)));
}

void LogGrassCacheSummary() {
	LogGrassTerrainSummary();
	LogGrassSweepSummary();
	LogGrassBoundSummary();
	if (g_emptyMode == empty::Mode::Compare)
		g_log("GrassEmpty: compared %u, mismatches %u", g_proven.load(), g_mismatches.load());
	else if (g_emptyMode == empty::Mode::Skip)
		g_log("GrassEmpty: skipped %u", g_proven.load());
	if (g_table)
		g_log("GrassCache: requests %u, %s %u, stored %u, empty %u, skipped %u, density changes %u",
		      g_requests.load(), g_replay ? "hits" : "would reuse", g_hits.load(), g_kept.load(), g_empty.load(),
		      g_rejected.load(), g_changed.load());
}

}  // namespace obng::plugin
