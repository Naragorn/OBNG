#include "PoolBatch.h"

#include <windows.h>
#include "Memory.h"
#include "engine/memory/PoolBatch.h"

namespace obng::plugin {
namespace {
namespace batch = engine::memory::pool_batch;
namespace site = batch::engine;
namespace pool = engine::memory::pool_order::engine;
using Handle = batch::Handle;
using Release = void(__thiscall*)(void*);

thread_local site::Context* t_active = nullptr;
LogFn g_log = nullptr;
bool g_compare = false;
SRWLOCK g_lock = SRWLOCK_INIT;
batch::Counts g_counts;

BOOL Decommit(Handle address, Handle bytes, Handle flags) {
	const auto imported = *static_cast<decltype(&VirtualFree)*>(pool::Pointer(site::kImport));
	return imported(pool::Pointer(address), bytes, flags);
}

bool PlanOnly(Handle, Handle, Handle) { return true; }

template<bool Compare>
BOOL __stdcall Drop(Handle address, Handle bytes, Handle flags) {
	if constexpr (Compare) {
		site::Page(t_active, PlanOnly, address, bytes, flags);
		const auto result = Decommit(address, bytes, flags);
		if (!result && t_active) ++t_active->batch.counts.failed;
		return result;
	} else {
		return site::Page(t_active, Decommit, address, bytes, flags);
	}
}

template<bool Compare>
void __fastcall Process(void* self, void*) {
	const auto release = [](Handle poolHandle) {
		reinterpret_cast<Release>(site::kOne)(pool::Pointer(poolHandle));
	};
	const auto handle = reinterpret_cast<Handle>(self);
	batch::Counts next;
	if constexpr (Compare) next = site::Run(t_active, PlanOnly, handle, release);
	else next = site::Run(t_active, Decommit, handle, release);
	if (!next.calls) return;
	// Only once per non-empty pool. No logging inside the heap lock.
	AcquireSRWLockExclusive(&g_lock);
	g_counts.Add(next);
	ReleaseSRWLockExclusive(&g_lock);
}

bool SameImport() {
	auto kernel = GetModuleHandleA("kernel32.dll");
	if (!kernel) return false;
	const auto expected = GetProcAddress(kernel, "VirtualFree");
	return expected && pool::Load<Handle>(site::kImport) == reinterpret_cast<Handle>(expected);
}
}  // namespace

void InstallPoolBatch(const char* iniPath, LogFn log, bool original) {
	static_assert(batch::kDecommit == MEM_DECOMMIT);
	const unsigned mode = GetPrivateProfileIntA("Route", "PoolBatch", 0, iniPath);
	if (!mode || g_log) return;
	if (mode > 2 || !original || !SameImport()) {
		log("PoolBatch: invalid mode, changed pool path or VirtualFree import, off");
		return;
	}
	g_compare = mode == 1;
	const site::Patch patch{
		reinterpret_cast<Handle>(g_compare ? &Process<true> : &Process<false>),
		reinterpret_cast<Handle>(g_compare ? &Drop<true> : &Drop<false>)};
	const auto result = patch.Apply(&SafeWrite);
	if (result != site::Result::Installed) {
		log(result == site::Result::RollbackFailed ?
		    "PoolBatch: failed rollback at 0x004026F2, pass-through only" :
		    "PoolBatch: patch refused or write failed, off");
		return;
	}
	g_log = log;
	log("PoolBatch: %s adjacent decommits at 0x004026F2 under the 0x00402770 pool lock",
	    g_compare ? "count" : "group");
}

void LogPoolBatchSummary() {
	if (!g_log) return;
	AcquireSRWLockExclusive(&g_lock);
	const batch::Counts c = g_counts;
	g_counts = {};
	ReleaseSRWLockExclusive(&g_lock);
	if (c.calls) {
		g_log("PoolBatch: %s %u pages, %u single %u grouped %u calls %u refused %u retries %u failed",
		      g_compare ? "plan" : "issue", c.pages, c.singles, c.ranges, c.calls, c.refused, c.retries, c.failed);
	}
}
}  // namespace obng::plugin
