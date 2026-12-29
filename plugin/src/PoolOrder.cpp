#include "PoolOrder.h"

#include <windows.h>
#include <atomic>
#include <memory>
#include <new>

#include "NativeCachePatch.h"
#include "engine/diagnostics/ImageSpan.h"
#include "engine/memory/PoolOrder.h"

namespace obng::plugin {
namespace {
namespace order = engine::memory::pool_order;
namespace eng = order::engine;
using Status = order::Status;
using Handle = order::Handle;
using Original = Handle(__thiscall*)(void*, Handle);

std::unique_ptr<order::Workspace> g_work;
std::atomic_flag g_busy{};
LogFn g_log = nullptr;
bool g_timing = false;
unsigned g_mode = 0;
double g_toMs = 0;

// Updated once per sort, only when observing. Never log inside the heap lock.
struct Counts {
	UInt32 sorts{}, used{}, small{}, shape{}, chain{}, capacity{}, busy{}, mismatches{};
	UInt64 blocks{}, indexed{}, ticks{}, longest{}, peakAt{};
	UInt32 peakBlocks{}, peakStride{};
};
SRWLOCK g_lock = SRWLOCK_INIT;
Counts g_counts;

inline UInt64 Now() {
	LARGE_INTEGER time;
	QueryPerformanceCounter(&time);
	return time.QuadPart;
}

void Note(Status status, const order::Pool& pool, UInt64 start, UInt64 end, bool mismatch) {
	const UInt64 elapsed = end - start;
	AcquireSRWLockExclusive(&g_lock);
	auto& c = g_counts;
	++c.sorts;
	c.blocks += pool.count;
	c.ticks += elapsed;
	c.mismatches += mismatch;
	if (elapsed > c.longest) {
		c.longest = elapsed;
		c.peakAt = start;
		c.peakBlocks = pool.count;
		c.peakStride = pool.step;
	}
	if (g_mode != 0) {
		switch (status) {
			case Status::Ready: ++c.used; c.indexed += pool.count; break;
			case Status::Small: ++c.small; break;
			case Status::Shape: ++c.shape; break;
			case Status::Chain: ++c.chain; break;
			case Status::Capacity: ++c.capacity; break;
		}
	}
	ReleaseSRWLockExclusive(&g_lock);
}

template<bool Check, bool Time, bool MeasureOriginal>
Handle __fastcall Sort(void* pool, void*, Handle head) {
	const auto original = reinterpret_cast<Original>(eng::kSort);
	if constexpr (!MeasureOriginal) {
		// 0x00402651 holds the heap lock. Also decline reentry if a
		// foreign caller or diagnostic hook arrives during a comparison.
		if (g_busy.test_and_set(std::memory_order_acquire)) {
			if constexpr (Time) {
				AcquireSRWLockExclusive(&g_lock);
				++g_counts.busy;
				ReleaseSRWLockExclusive(&g_lock);
			}
			return original(pool, head);
		}
	}
	const UInt64 before = Time ? Now() : 0;
	const eng::Source source(reinterpret_cast<Handle>(pool));
	Status status = Status::Small;
	bool mismatch = false;
	Handle answer;
	if constexpr (MeasureOriginal) {
		answer = original(pool, head);
	} else {
		order::Index index(source.pool);
		status = source.Prepare(index, *g_work, head);
		if (Check || status != Status::Ready) {
			answer = original(pool, head);
			if constexpr (Check) {
				if (status == Status::Ready) mismatch = !index.Same(*g_work, source.port, answer);
			}
		} else {
			answer = index.Ordered(*g_work, eng::Port::Write);
		}
		g_busy.clear(std::memory_order_release);
	}
	if constexpr (Time) Note(status, source.pool, before, Now(), mismatch);
	return answer;
}
}  // namespace

void InstallPoolOrder(const char* iniPath, LogFn log) {
	if (g_log) return;
	g_mode = GetPrivateProfileIntA("Route", "PoolOrder", 0, iniPath);
	g_timing = GetPrivateProfileIntA("Route", "PoolOrderTiming", 0, iniPath) == 1;
	if (!g_mode && !g_timing) return;
	const auto hook = g_mode == 0 ? &Sort<false,true,true> :
	                  g_mode == 1 ? &Sort<true,true,false> :
	                  g_timing ? &Sort<false,true,false> : &Sort<false,false,false>;
	const native::Call call{eng::kCall, eng::kSort, reinterpret_cast<const void*>(hook)};
	using engine::diagnostics::MatchesImage;
	if (g_mode > 2 || !call.Matches() ||
	    !MatchesImage(eng::kSort, 0x00402278, 0x31baa675u) ||
	    !MatchesImage(0x00402640, 0x00402730, 0xa713cabfu)) {
		log("PoolOrder: invalid mode or changed pool sort 0x00402190 / release 0x00402640, off");
		return;
	}
	LARGE_INTEGER frequency;
	if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0) {
		log("PoolOrder: no clock, off");
		return;
	}
	g_toMs = 1000.0 / static_cast<double>(frequency.QuadPart);
	if (g_mode) {
		g_work.reset(new (std::nothrow) order::Workspace);
		if (!g_work) {
			log("PoolOrder: no workspace for a checked order, off");
			return;
		}
	}
	if (!call.Write(true)) {
		g_work.reset();
		log("PoolOrder: could not redirect 0x00402697, off");
		return;
	}
	g_log = log;
	log("PoolOrder: mode %u at 0x00402697, workspace %u bytes, event timing %s", g_mode,
	    g_work ? static_cast<UInt32>(sizeof(*g_work)) : 0u, g_timing ? "on" : "off");
}

bool TimingPoolOrder() { return g_log && g_timing; }

void LogPoolOrderSummary() {
	if (!g_log || (!g_timing && g_mode != 1)) return;
	AcquireSRWLockExclusive(&g_lock);
	const Counts c = g_counts;
	g_counts = Counts{};
	ReleaseSRWLockExclusive(&g_lock);
	if (!c.sorts && !c.busy) return;
	g_log("PoolOrder: mode %u sorts %u blocks %llu indexed %u / %llu mismatches %u "
	      "fallback small %u shape %u chain %u capacity %u busy %u total %.3f ms "
	      "longest %.3f ms at %llu for %u blocks size %u", g_mode, c.sorts, c.blocks, c.used, c.indexed, c.mismatches,
	      c.small, c.shape, c.chain, c.capacity, c.busy, static_cast<double>(c.ticks) * g_toMs,
	      static_cast<double>(c.longest) * g_toMs, c.peakAt, c.peakBlocks, c.peakStride);
}

}  // namespace obng::plugin
