#include "TopicSort.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <new>
#include <vector>

#include "StartupModeLogic.h"
#include "TopicSortLogic.h"

namespace obng::plugin {

namespace {

namespace ts = obng::plugin::topic_sort;
namespace sm = obng::plugin::startup_mode;

// TESTopic::SortTopics(BSSimpleList<TESTopic*>* list): cdecl, one argument, 0 = the data handler's topic list at
// +0x7C. Read 2026-12-07 in the bytes of the original exe (md5 cdd2f0c5): mov eax,[esp+4]; test eax,eax; push ebp;
// mov ebp,eax; jne +9; mov ebp,[0x00B33A98]; add ebp,7Ch; ... ret. tes4decomp TESTopic.cpp "FUNCTION PC1.2.1 0x0052F6D0".
constexpr UInt32 kSortTopics = 0x0052F6D0;
constexpr UInt8 kSortTopicsBytes[] = {0x8B, 0x44, 0x24, 0x04, 0x85, 0xC0};  // mov eax,[esp+4]; test eax,eax
constexpr UInt32 kDataHandlerPointer = 0x00B33A98;                          // the TESDataHandler instance's address
constexpr UInt32 kTopicListOffset = 0x7C;                                   // TESDataHandler::listTopics (tes4decomp 07C)
constexpr UInt32 kNameOffset = 0x1C;                                        // the topic's name string (TESFullName), read in the sort: mov eax,[edi+1Ch]
// The comparison the game calls: _mbsicmp, 0x009836C9, cdecl (str1, str2) -> int (read: a wrapper pushing the locale 0
// and calling _mbsicmp_l; the sort's call at 0x0052F745 targets it).
constexpr UInt32 kMbsicmp = 0x009836C9;
constexpr UInt32 kEmptyName = 0x00A2F7EC;  // the game's own "" the sort substitutes for a null name

using SortFn = void(__cdecl*)(UInt32 list);
using MbsicmpFn = int(__cdecl*)(const unsigned char*, const unsigned char*);

struct Node {
	UInt32 item;
	UInt32 next;
};

SortFn g_original = nullptr;
LogFn g_log = nullptr;
sm::Mode g_mode = sm::Mode::Off;
double g_ticksPerMs = 0.0;
std::atomic<std::uint64_t> g_calls{0}, g_items{0}, g_ticks{0}, g_longest{0}, g_compared{0}, g_mismatches{0}, g_skipped{0};

Node* NodeAt(UInt32 handle) {
	return reinterpret_cast<Node*>(static_cast<std::uintptr_t>(handle));
}

UInt32 HeadOf(UInt32 list) {
	if (list != 0) {
		return list;
	}
	const UInt32 handler = *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(kDataHandlerPointer));
	return handler + kTopicListOffset;
}

// The items of the nodes up to the first node without one: what the game's passes reach.
void Collect(UInt32 head, std::vector<ts::Handle>& out) {
	for (UInt32 node = head; node != 0 && NodeAt(node)->item != 0; node = NodeAt(node)->next) {
		out.push_back(NodeAt(node)->item);
	}
}

void WriteBack(UInt32 head, const std::vector<ts::Handle>& items) {
	UInt32 node = head;
	for (const ts::Handle item : items) {
		NodeAt(node)->item = item;
		node = NodeAt(node)->next;
	}
}

int CompareNames(ts::Handle a, ts::Handle b) {
	const auto name = [](ts::Handle topic) {
		const UInt32 text = *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(topic + kNameOffset));
		return reinterpret_cast<const unsigned char*>(static_cast<std::uintptr_t>(text != 0 ? text : kEmptyName));
	};
	return reinterpret_cast<MbsicmpFn>(static_cast<std::uintptr_t>(kMbsicmp))(name(a), name(b));
}

// The merge sort on a copy of the prefix; false when there is no memory (the caller leaves the sort to the game).
bool Sorted(UInt32 head, std::vector<ts::Handle>& items) {
	try {
		Collect(head, items);
		const std::size_t n = ts::SortLength(items.data(), items.size());
		if (n != 0) {
			std::vector<ts::Handle> scratch(n);
			ts::StableSort(items.data(), scratch.data(), n, CompareNames);
		}
		return true;
	} catch (const std::bad_alloc&) {
		return false;
	}
}

void Count(std::uint64_t items, std::uint64_t ticks) {
	g_calls.fetch_add(1, std::memory_order_relaxed);
	g_items.fetch_add(items, std::memory_order_relaxed);
	g_ticks.fetch_add(ticks, std::memory_order_relaxed);
	std::uint64_t seen = g_longest.load(std::memory_order_relaxed);
	while (ticks > seen && !g_longest.compare_exchange_weak(seen, ticks, std::memory_order_relaxed)) {
	}
}

void __cdecl Replacement(UInt32 list) {
	LARGE_INTEGER from;
	LARGE_INTEGER to;
	QueryPerformanceCounter(&from);
	const UInt32 head = HeadOf(list);
	std::vector<ts::Handle> mine;
	bool rebuilt = false;
	if (sm::RunsRebuilt(g_mode)) {
		rebuilt = Sorted(head, mine);
		if (!rebuilt) {
			g_skipped.fetch_add(1, std::memory_order_relaxed);
		}
	}
	if (rebuilt && g_mode == sm::Mode::On) {
		WriteBack(head, mine);
	} else {
		g_original(list);
		if (rebuilt) {  // check: the game's order stays; the rebuilt one is held against it
			std::vector<ts::Handle> theirs;
			try {
				Collect(head, theirs);
				g_compared.fetch_add(1, std::memory_order_relaxed);
				if (theirs.size() != mine.size() || ts::FirstDifference(mine.data(), theirs.data(), mine.size()) != mine.size()) {
					g_mismatches.fetch_add(1, std::memory_order_relaxed);
				}
			} catch (const std::bad_alloc&) {
				g_skipped.fetch_add(1, std::memory_order_relaxed);
			}
		} else if (g_mode == sm::Mode::Observe) {
			mine.clear();
			try {
				Collect(head, mine);
			} catch (const std::bad_alloc&) {
			}
		}
	}
	QueryPerformanceCounter(&to);
	Count(mine.size(), static_cast<std::uint64_t>(to.QuadPart - from.QuadPart));
}

}  // namespace

void InstallTopicSort(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	const sm::Mode mode = sm::ModeOf(static_cast<int>(GetPrivateProfileIntA("Route", "TopicSort", 0, iniPath)));
	if (mode == sm::Mode::Off) {
		return;  // no patch: the game's sort
	}
	g_log = log;
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	g_mode = mode;
	void* original = nullptr;
	if (!InstallEntryDetour("the topic sort 0x0052F6D0", kSortTopics, kSortTopicsBytes, sizeof(kSortTopicsBytes), reinterpret_cast<const void*>(&Replacement),
	                        &original, log, DetourRole::Route)) {
		g_mode = sm::Mode::Off;
		return;
	}
	g_original = reinterpret_cast<SortFn>(original);
	log("Route: topic sort (%s) - the topic list is %s", sm::Name(mode),
	    mode == sm::Mode::Observe ? "sorted as the game does, counted and timed"
	    : mode == sm::Mode::On    ? "sorted by a stable merge sort over the game's own name comparison"
	                              : "sorted as the game does and by the merge sort beside it, the two orders compared");
}

void LogTopicSortSummary() {
	if (g_mode == sm::Mode::Off || g_log == nullptr || g_calls.load(std::memory_order_relaxed) == 0) {
		return;
	}
	ts::Counts c;
	c.calls = g_calls.load(std::memory_order_relaxed);
	c.items = g_items.load(std::memory_order_relaxed);
	c.ticks = g_ticks.load(std::memory_order_relaxed);
	c.longest = g_longest.load(std::memory_order_relaxed);
	c.compared = g_compared.load(std::memory_order_relaxed);
	c.mismatches = g_mismatches.load(std::memory_order_relaxed);
	c.skipped = g_skipped.load(std::memory_order_relaxed);
	char line[400];
	ts::FormatSummary(c, sm::Name(g_mode), g_ticksPerMs, line, sizeof(line));
	g_log("%s", line);
}

}  // namespace obng::plugin
