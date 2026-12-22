#include "NativeCaches.h"
#include "NativeCachePatch.h"
#include "engine/loading/EnableChildIndex.h"
#include <windows.h>

namespace obng::plugin::native {
namespace {
using namespace engine::children;
// 1.2.0416, TESDataHandler.cpp CompileFiles and both E8 callers below.
// ExtraDataList.cpp Add/RemoveEnableStateChild and 424A9D..424AF7,
// 424B1D..424B46. ChildList follows the 12-byte extra header. The
// engine still creates the extra and allocates every linked-list node.
constexpr Id kCompile = 0x0044F3D0, kAdd = 0x00424A70, kRemove = 0x00424B10;
constexpr Id kGet = 0x0041E210, kHead = 0x00446CB0;
using AddFn = void(__thiscall*)(Id,Id);
using LoadFn = int(__thiscall*)(Id,bool,bool);
struct Load {
	Index index;
	unsigned seen = 0, inserted = 0, existing = 0, skipped = 0, removed = 0, errors = 0;
	bool disabled = false;
};
thread_local Load* current = nullptr;
LogFn logger;
UInt32 setting;
bool timing;

Node Read(Id head) {
	Node n;
	std::memcpy(&n, reinterpret_cast<const void*>(head), sizeof(n));
	return n;
}

Id Head(Id parent) {
	const auto data = reinterpret_cast<Id(__thiscall*)(Id,UInt8)>(kGet)(parent, 0x40);
	return data ? data + 12 : 0;
}

void __fastcall Remove(Id parent, Id, Id child) {
	if (current && !current->disabled && child) current->index.Forget(Head(parent));
	reinterpret_cast<AddFn>(kRemove)(parent, child);
	if (current) ++current->removed;
}

void __fastcall Add(Id parent, Id, Id child) {
	const auto original = reinterpret_cast<AddFn>(kAdd);
	Load* load = current;
	if (!load || load->disabled || !child) return original(parent, child);
	++load->seen;
	const auto list = Head(parent);
	Decision plan = Decision::Original;
	try {
		plan = load->index.Plan(list, child, Read);
	} catch (...) {
		load->disabled = true;
		++load->errors;
	}
	if (plan == Decision::Original) {
		++load->skipped;
		return original(parent, child);
	}
	const Node before = Read(list);
	const bool insert = plan == Decision::Insert;
	if (setting == 1) original(parent, child);
	else if (insert) reinterpret_cast<AddFn>(kHead)(list, child);
	const Node after = Read(list);
	if (after == before ? insert : (!insert || after.child != child)) {
		load->disabled = true;
		++load->errors;
		return;
	}
	if (!insert) {
		++load->existing;
		return;
	}
	++load->inserted;
	try {
		load->index.Applied(list, child, after);
	} catch (...) {
		load->disabled = true;
		++load->errors;
	}
}

int __fastcall Compile(Id handler, Id, bool downloaded, bool update) {
	const auto original = reinterpret_cast<LoadFn>(kCompile);
	if (current) {
		current->disabled = true;
		return original(handler, downloaded, update);
	}
	LARGE_INTEGER start{}, end{}, frequency{};
	if (timing) QueryPerformanceCounter(&start);
	Load load;
	current = setting ? &load : nullptr;
	struct Reset { ~Reset() { current = nullptr; } } reset;
	const auto result = original(handler, downloaded, update);
	current = nullptr;
	load.index = {};
	if (timing) {
		QueryPerformanceCounter(&end);
		QueryPerformanceFrequency(&frequency);
	}
	const double ms = frequency.QuadPart ? 1000.0 * (end.QuadPart - start.QuadPart) / frequency.QuadPart : 0;
	logger("EnableChildIndex: mode %u, %u adds, %u inserted, %u duplicates, %u original, %u removes, %u errors, compile %.3f ms",
	       setting, load.seen, load.inserted, load.existing, load.skipped, load.removed, load.errors, ms);
	return result;
}
}  // namespace

bool InstallChildren(UInt32 mode, bool measure, LogFn log) {
	const auto compile = reinterpret_cast<const void*>(&Compile);
	const Call loads[] = {{0x004067C7,kCompile,compile}, {0x004645B0,kCompile,compile}};
	const Call all[] = {loads[0],loads[1],{0x004E29CC,kRemove,reinterpret_cast<const void*>(&Remove)},
	                   {0x0042657D,kAdd,reinterpret_cast<const void*>(&Add)}};
	const UInt8 membership[] = {0x8d,0x4e,0x0c,0x8b,0xc1,0x85,0xc0,0x74,0x0b,0x39,0x18};
	const UInt8 head[] = {0x53,0xe8,0xb9,0x21,0x02,0x00};
	const UInt8 get[] = {0x6a,0x40,0xe8,0x6c,0x97,0xff,0xff};
	if (mode && (!Verify(0x00424ADD, membership, sizeof(membership)) ||
	    !Verify(0x00424AF1, head, sizeof(head)) || !Verify(0x00424A9D, get, sizeof(get)))) return false;
	logger = log;
	setting = mode;
	timing = measure;
	return mode ? InstallCalls(all) : InstallCalls(loads);
}
}  // namespace obng::plugin::native
