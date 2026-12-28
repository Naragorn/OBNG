#include "GrassCache.h"

#include <windows.h>
#include <atomic>
#include <cstddef>
#include <cstring>
#include <new>

#include "CodeWriter.h"
#include "GrassCacheStorage.h"
#include "Memory.h"

namespace obng::plugin {
namespace {

namespace gc = engine::render::grass_cache;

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
std::atomic<UInt32> g_requests{}, g_hits{}, g_kept{}, g_empty{}, g_rejected{}, g_changed{};
struct Pending {
	const Request& request;
	gc::Patch& patch;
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
	auto& patch = pending.patch;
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
		if (r.seed == seed && r.x == x && r.y == y && r.node == node && r.param == param)
			Record(*capture, positions, colours, count);
	}
	reinterpret_cast<AddFn>(kAdd)(seed, x, y, node, param, positions, colours, count);
}

void __cdecl Place(Request request) {
	auto create = reinterpret_cast<CreateFn>(kCreate);
	gc::Patch patch;
	if (!g_table || g_pending || !Identify(request, patch.key)) {
		++g_rejected;
		auto* outer = g_pending;
		g_pending = nullptr;
		create(request);
		g_pending = outer;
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
	Pending pending{request, patch, false};
	g_pending = &pending;
	create(request);
	g_pending = nullptr;
	if (!pending.submitted) ++g_empty;
}

bool Redirect(UInt32 site, UInt32 target) {
	UInt8 bytes[5];
	CodeWriter code(bytes, sizeof(bytes), site);
	code.CallRelative(target);
	return !code.Overflowed() && code.Size() == sizeof(bytes) && SafeWrite(site, bytes, sizeof(bytes));
}

}  // namespace

void InstallGrassCache(const char* iniPath, LogFn log) {
	if (!iniPath || g_table) return;
	const auto mode = GetPrivateProfileIntA("Route", "GrassCache", 0, iniPath);
	if (mode != 1 && mode != 2) return;
	if (GetPrivateProfileIntA("Route", "GrassChunkIndex", 0, iniPath) != 0 ||
	    !Verify(kCreateSite, kCreateBytes, sizeof(kCreateBytes)) || !Verify(kAddSite, kAddBytes, sizeof(kAddBytes))) {
		log("GrassCache: off, conflicting grass route or changed placement calls");
		return;
	}
	auto* table = new (std::nothrow) grass_storage::Table;
	if (!table) {
		log("GrassCache: off, no table memory");
		return;
	}
	if (!Redirect(kAddSite, reinterpret_cast<UInt32>(&Submit)) || !Redirect(kCreateSite, reinterpret_cast<UInt32>(&Place))) {
		if (!Verify(kAddSite, kAddBytes, sizeof(kAddBytes)) && !SafeWrite(kAddSite, kAddBytes, sizeof(kAddBytes)))
			log("GrassCache: the submission call remains pass-through");
		delete table;
		log("GrassCache: off, could not redirect placement calls");
		return;
	}
	g_log = log;
	g_replay = mode == 2;
	grass_storage::Start(*table, iniPath, log);
	g_table = table;
	log("GrassCache: %s, %u patches, %u bytes", g_replay ? "replay" : "record only", table->capacity, UInt32(sizeof(*table)));
}

void LogGrassCacheSummary() {
	if (g_table)
		g_log("GrassCache: requests %u, %s %u, stored %u, empty %u, skipped %u, density changes %u",
		      g_requests.load(), g_replay ? "hits" : "would reuse", g_hits.load(), g_kept.load(), g_empty.load(),
		      g_rejected.load(), g_changed.load());
}

}  // namespace obng::plugin
