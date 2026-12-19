#pragma once
// [Probe] HangWatch: the counts the engine's loads wait for, read from the loader's objects when the game stands still.
//
// Why: 2026-12-18 (run lod-merge-travel/20261218-221412-slot1) a first load never ended. The main thread stood in
// IOManager::LoadQueuedPriority 0x00434020, every loader thread was asleep, and nothing said which count was left.
//
// Read in Oblivion.exe 1.2.416 (objdump; names from tes4decomp TESShared/IOManager, BSTaskManager.h, ModelLoader.h):
// - The loop (0x004340E0 - 0x004341AE) ends when this sum is 0: the task manager's bucket counts [+0x2C] from 0 up to
//   priority * 3 + 2, the post-process queue's count, the clone queue's count, the clones running [+0x24].
// - The manager is [0x00B33A10], its vtable 0x00A365AC (constructor 0x00434480, 0x12 buckets: 6 priorities x 3 files);
//   +0x18 all tasks in its map, +0x1C threads paused, +0x20 pauses asked for, +0x24 threads, +0x28 the threads' array,
//   +0x34 the post-process queue, +0x38 the priority a load waits for (6 = none waits).
// - The clone thread is [[0x00B33A1C] + 0x18]: +0x24 running, +0x28 its queue.
// - Every count getter is 0x00438DB0 (mov eax,[ecx+0x18]; ret): a map's and a queue's count is at +0x18.
// - A thread object (constructor 0x00430E00): +0x08 its id, +0x0C the wake semaphore's count, +0x18 the pause
//   semaphore's. A task queued with the wake count at 0 and the thread asleep is a wake that got lost (derived). The
//   engine's own pause count: 1 on the clone thread at rest; on the loader thread it only grows (measured 2026-12-19:
//   921 to 1499 over a run's loads), so there two readings tell whether the thread went on, not whether it is paused.
// 64-bit clean: the game's addresses are 32-bit handles behind a read port.
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::engine::diagnostics::loader_counts {

constexpr std::uint32_t kManagerAt = 0x00B33A10, kManagerVtable = 0x00A365AC, kModelLoaderAt = 0x00B33A1C;
constexpr std::uint32_t kCountOffset = 0x18;
constexpr unsigned kPriorities = 6, kFilesAPriority = 3, kBuckets = kPriorities * kFilesAPriority, kThreadsShown = 4;

struct Thread {
	std::uint32_t id = 0;
	std::int32_t wake = 0, pause = 0;
};

struct Counts {
	std::uint32_t tasks = 0;              // every task in the manager's map
	std::int32_t buckets[kBuckets] = {};  // by priority, three a priority
	std::uint32_t postProcess = 0;        // finished by a loader thread, waiting for the main thread
	std::uint32_t clonesQueued = 0;
	std::int32_t clonesRunning = 0;
	std::uint32_t waitingFor = kPriorities;  // the priority a load waits for; kPriorities = none waits
	std::uint32_t threadsPaused = 0, pausesAsked = 0, threads = 0;
	unsigned shown = 0;
	Thread loader[kThreadsShown];
	Thread clone;
};

// read(address, out) -> bool: one 32-bit word of the game, false when it cannot be read.
template <class ReadWord>
bool ReadThread(ReadWord&& read, std::uint32_t at, Thread& out) {
	std::uint32_t wake = 0, pause = 0;
	if (at == 0 || !read(at + 0x08, out.id) || !read(at + 0x0C, wake) || !read(at + 0x18, pause)) {
		return false;
	}
	out.wake = static_cast<std::int32_t>(wake);
	out.pause = static_cast<std::int32_t>(pause);
	return true;
}

// The count of the queue whose pointer lies at `at`.
template <class ReadWord>
bool ReadQueueCount(ReadWord&& read, std::uint32_t at, std::uint32_t& out) {
	std::uint32_t queue = 0;
	return read(at, queue) && queue != 0 && read(queue + kCountOffset, out);
}

// False when the objects are not there (too early) or not the engine's own.
template <class ReadWord>
bool Read(ReadWord&& read, Counts& out) {
	std::uint32_t manager = 0, vtable = 0, buckets = 0, threads = 0, models = 0, clone = 0, running = 0;
	if (!read(kManagerAt, manager) || manager == 0 || !read(manager, vtable) || vtable != kManagerVtable) {
		return false;
	}
	if (!read(manager + kCountOffset, out.tasks) || !read(manager + 0x1C, out.threadsPaused) || !read(manager + 0x20, out.pausesAsked)
	    || !read(manager + 0x24, out.threads) || !read(manager + 0x28, threads) || threads == 0 || !read(manager + 0x2C, buckets) || buckets == 0
	    || !ReadQueueCount(read, manager + 0x34, out.postProcess) || !read(manager + 0x38, out.waitingFor)) {
		return false;
	}
	for (unsigned i = 0; i < kBuckets; ++i) {
		std::uint32_t count = 0;
		if (!read(buckets + i * 4, count)) {
			return false;
		}
		out.buckets[i] = static_cast<std::int32_t>(count);
	}
	out.shown = 0;
	for (unsigned i = 0; i < out.threads && i < kThreadsShown; ++i) {
		std::uint32_t thread = 0;
		if (!read(threads + i * 4, thread) || !ReadThread(read, thread, out.loader[i])) {
			return false;
		}
		++out.shown;
	}
	if (!read(kModelLoaderAt, models) || models == 0 || !read(models + 0x18, clone) || !ReadThread(read, clone, out.clone)
	    || !read(clone + 0x24, running) || !ReadQueueCount(read, clone + 0x28, out.clonesQueued)) {
		return false;
	}
	out.clonesRunning = static_cast<std::int32_t>(running);
	return true;
}

// The bucket counts the loop adds up for a load of `priority`.
constexpr std::int32_t TasksUpTo(const Counts& counts, std::uint32_t priority) {
	std::int32_t sum = 0;
	for (unsigned i = 0; i < kBuckets && i < (priority + 1) * kFilesAPriority; ++i) {
		sum += counts.buckets[i];
	}
	return sum;
}

// One line for the log.
inline void Describe(const Counts& counts, char* out, std::size_t size) {
	std::size_t at = 0;
	const auto add = [&](const char* format, auto... values) {
		if (at < size) {
			const int wrote = std::snprintf(out + at, size - at, format, values...);
			at += wrote > 0 ? static_cast<std::size_t>(wrote) : 0;
		}
	};
	if (counts.waitingFor < kPriorities) {
		add("a load waits for priority %u and below: %d tasks, ", static_cast<unsigned>(counts.waitingFor),
		    static_cast<int>(TasksUpTo(counts, counts.waitingFor)));
	} else {
		add("no load waits: %d tasks, ", static_cast<int>(TasksUpTo(counts, kPriorities - 1)));
	}
	add("%u for the main thread, %u clones queued, %d cloning; the task map holds %u, by priority", static_cast<unsigned>(counts.postProcess),
	    static_cast<unsigned>(counts.clonesQueued), static_cast<int>(counts.clonesRunning), static_cast<unsigned>(counts.tasks));
	for (unsigned i = 0; i < kBuckets; i += kFilesAPriority) {
		add(" %d/%d/%d", static_cast<int>(counts.buckets[i]), static_cast<int>(counts.buckets[i + 1]), static_cast<int>(counts.buckets[i + 2]));
	}
	add("; %u of %u loader threads paused (asked %u)", static_cast<unsigned>(counts.threadsPaused), static_cast<unsigned>(counts.threads),
	    static_cast<unsigned>(counts.pausesAsked));
	for (unsigned i = 0; i < counts.shown; ++i) {
		add(", loader %u wake %d pause %d", static_cast<unsigned>(counts.loader[i].id), static_cast<int>(counts.loader[i].wake),
		    static_cast<int>(counts.loader[i].pause));
	}
	add(", clone thread %u wake %d pause %d", static_cast<unsigned>(counts.clone.id), static_cast<int>(counts.clone.wake),
	    static_cast<int>(counts.clone.pause));
}

}  // namespace obng::engine::diagnostics::loader_counts
