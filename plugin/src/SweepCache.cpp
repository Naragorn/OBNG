// [Route] SweepCache: see SweepCache.h.

#include "SweepCache.h"

#include <windows.h>

#include <memory>

#include "engine/havok/SweepCacheLogic.h"

namespace obng::plugin {

namespace {

namespace sc = obng::engine::havok::sweep_cache;

// 0x008E5950: __thiscall (box, cache), RET 8 (read 0x008E5950-0x008E61D1).
constexpr UInt32 kCalc = 0x008E5950;
constexpr UInt8 kCalcBytes[] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0};  // push ebp; mov ebp,esp; and esp,-10h (read)
using CalcFn = void(__thiscall*)(void* self, const float* box, void* cache);

// The sweep's fields (read in the same function): the two offsets and the scale, the nodes, the three axes' arrays.
constexpr UInt32 kOffsetLow = 0x10;
constexpr UInt32 kOffsetHigh = 0x20;
constexpr UInt32 kScale = 0x30;
constexpr UInt32 kNodes = 0x40;
constexpr UInt32 kAxes = 0x4C;

// Actor::LineOfSight 0x005F2820: __thiscall, five arguments, RET 14h (read 0x005F2820-0x005F2E6D); the sight checks of
// this frame at 0x00B333BC (compared at 0x005F28FB, one added a ray at 0x005F2DD1).
constexpr UInt32 kSight = 0x005F2820;
constexpr UInt8 kSightBytes[] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF0};  // the same head (read)
constexpr UInt32 kSightRays = 0x00B333BC;
using SightFn = bool(__thiscall*)(void* self, bool ask, void* target, bool fromTheEye, SInt32* part, bool allAround);

// hkArray: data, size, capacity with the flag "not the array's own memory".
struct Array {
	UInt32 data;
	UInt32 size;
	UInt32 capacity;
};
static_assert(sizeof(Array) == 12);
constexpr UInt32 kNotOwned = 0x80000000u;

constexpr unsigned kMismatchLines = 20;
constexpr std::size_t kCheckPoints = 3 * (sc::kPointsAtMost + 1);

enum class Mode { kOff, kRoute, kCheck };

LogFn g_log = nullptr;
Mode g_mode = Mode::kOff;
void* g_original = nullptr;
volatile LONG g_busy = 0;  // the counts and the check's own cache
sc::Counts g_counts;       // written inside g_busy
unsigned g_mismatchLines = kMismatchLines;
std::unique_ptr<sc::EndPoint[]> g_own;
void* g_sightOriginal = nullptr;
volatile LONG g_inSight = 0;      // the check's: one sight check at a time
volatile LONG g_caches = 0;       // caches built in it
volatile bool g_rebuilt = false;  // its last asking, with the rebuild's caches

template <class T>
const T* At(const void* base, UInt32 offset) {
	return reinterpret_cast<const T*>(reinterpret_cast<UInt32>(base) + offset);
}

sc::Sweep SweepOf(const void* self) {
	sc::Sweep sweep;
	const Array* nodes = At<Array>(self, kNodes);
	sweep.nodes = reinterpret_cast<const sc::Node*>(nodes->data);
	sweep.nodeCount = nodes->size;
	const Array* axes = At<Array>(self, kAxes);
	for (int a = 0; a < 3; ++a) {
		sweep.axes[a] = {reinterpret_cast<const sc::EndPoint*>(axes[a].data), axes[a].size};
	}
	return sweep;
}

// The cache's head: three arrays that point into the memory behind them, full to the last point.
void WriteHead(Array* cache, std::uint32_t bodies) {
	const UInt32 points = sc::PointsFor(bodies);
	const UInt32 data = reinterpret_cast<UInt32>(cache + 3);
	for (UInt32 a = 0; a < 3; ++a) {
		cache[a] = {data + a * points * static_cast<UInt32>(sizeof(sc::EndPoint)), points, points | kNotOwned};
	}
}

void Count(std::uint32_t nodes, const sc::Result& result) {
	if (InterlockedCompareExchange(&g_busy, 1, 0) != 0) {
		return;  // another thread counts just now: this call goes uncounted
	}
	++g_counts.calls;
	g_counts.nodes += nodes;
	g_counts.bodies += result.bodies;
	g_counts.refused += result.done ? 0 : 1;
	InterlockedExchange(&g_busy, 0);
}

bool SameCache(const Array* cache, std::uint32_t bodies, bool* ties) {
	const UInt32 points = sc::PointsFor(bodies);
	const UInt32 data = reinterpret_cast<UInt32>(cache + 3);
	for (UInt32 a = 0; a < 3; ++a) {
		if (cache[a].size != points || cache[a].capacity != (points | kNotOwned) || cache[a].data != data + a * points * sizeof(sc::EndPoint)) {
			return false;
		}
		const sc::Same same = sc::Compare(reinterpret_cast<const sc::EndPoint*>(cache[a].data), g_own.get() + a * points, points);
		if (same == sc::Same::kNo) {
			return false;
		}
		*ties = *ties || same == sc::Same::kUpToTies;
	}
	return true;
}

void Check(void* self, const float* box, const sc::Sweep& sweep, const sc::Box& values, Array* cache) {
	reinterpret_cast<CalcFn>(g_original)(self, box, cache);
	if (InterlockedCompareExchange(&g_busy, 1, 0) != 0) {
		return;
	}
	const sc::Result result = sc::Build(sweep, values, g_own.get());
	++g_counts.calls;
	g_counts.nodes += sweep.nodeCount;
	g_counts.bodies += result.bodies;
	if (!result.done) {
		++g_counts.refused;
	} else {
		bool ties = false;
		++g_counts.compared;
		if (!SameCache(cache, result.bodies, &ties)) {
			++g_counts.mismatches;
			if (g_mismatchLines != 0) {
				--g_mismatchLines;
				g_log("Route: sweep cache 0x008E5950 MISMATCH - %u nodes; the original's axes hold %u %u %u points, the rebuild %u bodies", sweep.nodeCount, cache[0].size,
				      cache[1].size, cache[2].size, result.bodies);
			}
		}
		g_counts.ties += ties ? 1 : 0;
	}
	InterlockedExchange(&g_busy, 0);
}

void Fill(void* self, const float* box, const sc::Sweep& sweep, const sc::Box& values, Array* cache) {
	const sc::Result result = sc::Build(sweep, values, reinterpret_cast<sc::EndPoint*>(cache + 3));
	if (result.done) {
		WriteHead(cache, result.bodies);
	} else {
		reinterpret_cast<CalcFn>(g_original)(self, box, cache);
	}
	if (g_mode == Mode::kRoute) {
		Count(sweep.nodeCount, result);
	}
}

struct Answer {
	bool seen;
	SInt32 part;
	SInt32 rays;
};

bool Same(const Answer& a, const Answer& b) {
	return a.seen == b.seen && a.part == b.part && a.rays == b.rays;
}

void Judge(const Answer& first, const Answer& again, const Answer& third, bool rebuilt) {
	const bool changed = !Same(first, again);
	const bool other = !Same(again, third);
	if (InterlockedCompareExchange(&g_busy, 1, 0) == 0) {
		++g_counts.sights;
		g_counts.originalChanged += changed ? 1 : 0;
		g_counts.thirdRebuilt += rebuilt ? 1 : 0;
		(rebuilt ? g_counts.otherRebuilt : g_counts.otherOriginal) += other ? 1 : 0;
		InterlockedExchange(&g_busy, 0);
	}
	if (other && g_mismatchLines != 0) {
		--g_mismatchLines;
		g_log("Route: sweep cache - a sight check's third answer is another: %d (part %d, %d rays), %d (part %d, %d rays), with the %s cache %d (part %d, %d rays)", first.seen,
		      static_cast<int>(first.part), static_cast<int>(first.rays), again.seen, static_cast<int>(again.part), static_cast<int>(again.rays), rebuilt ? "rebuild's" : "original's",
		      third.seen, static_cast<int>(third.part), static_cast<int>(third.rays));
	}
}

// The check: the sight check as the game asks it, then twice more from the same start.
bool __fastcall Sight(void* self, void* /*edx*/, bool ask, void* target, bool fromTheEye, SInt32* part, bool allAround) {
	const auto original = reinterpret_cast<SightFn>(g_sightOriginal);
	if (InterlockedCompareExchange(&g_inSight, 1, 0) != 0) {
		return original(self, ask, target, fromTheEye, part, allAround);
	}
	auto& rays = *reinterpret_cast<SInt32*>(kSightRays);
	const SInt32 raysBefore = rays;
	const SInt32 partBefore = part != nullptr ? *part : 0;
	const auto once = [&] {
		rays = raysBefore;
		if (part != nullptr) {
			*part = partBefore;
		}
		const bool seen = original(self, ask, target, fromTheEye, part, allAround);
		return Answer{seen, part != nullptr ? *part : 0, rays - raysBefore};
	};
	g_caches = 0;
	const Answer first = once();
	if (g_caches != 0) {
		const Answer again = once();
		static bool s_turn = false;
		s_turn = !s_turn;
		g_rebuilt = s_turn;
		const Answer third = once();
		g_rebuilt = false;
		Judge(first, again, third, s_turn);
		rays = raysBefore + first.rays;
		if (part != nullptr) {
			*part = first.part;
		}
	}
	InterlockedExchange(&g_inSight, 0);
	return first.seen;
}

void __fastcall Calc(void* self, void* /*edx*/, const float* box, Array* cache) {
	const sc::Sweep sweep = SweepOf(self);
	const sc::Box values = sc::ToBox(box, box + 4, At<float>(self, kOffsetLow), At<float>(self, kOffsetHigh), At<float>(self, kScale));
	if (g_mode == Mode::kCheck && !g_rebuilt) {
		InterlockedIncrement(&g_caches);
		Check(self, box, sweep, values, cache);
	} else {
		Fill(self, box, sweep, values, cache);
	}
}

}  // namespace

void InstallSweepCache(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	const UINT value = GetPrivateProfileIntA("Route", "SweepCache", 0, iniPath);
	g_mode = value == 1 ? Mode::kRoute : value == 2 ? Mode::kCheck : Mode::kOff;
	if (g_mode == Mode::kOff) {
		return;
	}
	g_log = log;
	if (g_mode == Mode::kCheck) {
		g_own = std::make_unique<sc::EndPoint[]>(kCheckPoints);
	}
	if (!InstallEntryDetour("sweep cache 0x008E5950 (the bodies near a sight check)", kCalc, kCalcBytes, sizeof(kCalcBytes), reinterpret_cast<const void*>(&Calc),
	                        &g_original, log, g_mode == Mode::kRoute ? DetourRole::Route : DetourRole::Shadow)) {
		g_mode = Mode::kOff;
		return;
	}
	if (g_mode == Mode::kCheck) {
		InstallEntryDetour("sight check 0x005F2820 (asked twice more, the last time in turn with the rebuild's caches)", kSight, kSightBytes, sizeof(kSightBytes),
		                   reinterpret_cast<const void*>(&Sight), &g_sightOriginal, log, DetourRole::Shadow);
	}
	log(g_mode == Mode::kRoute ? "Route: sweep cache 0x008E5950 - the rebuild runs: the same end points in order, by position instead of by a sort"
	                           : "Route: sweep cache 0x008E5950 - the check: the original runs, the rebuild fills a cache of its own, both compared");
}

void LogSweepCacheSummary() {
	if (g_mode == Mode::kOff) {
		return;
	}
	while (InterlockedCompareExchange(&g_busy, 1, 0) != 0) {
		YieldProcessor();
	}
	const sc::Counts counts = g_counts;
	g_counts = sc::Counts{};
	InterlockedExchange(&g_busy, 0);
	char line[640];
	sc::FormatSummary(counts, g_mode == Mode::kCheck, line, sizeof(line));
	g_log("%s", line);
}

}  // namespace obng::plugin
