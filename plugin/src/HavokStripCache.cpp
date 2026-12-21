#include "NativeCaches.h"
#include "NativeCachePatch.h"
#include "engine/physics/HavokStripCache.h"
#include <windows.h>
#include <atomic>

namespace obng::plugin::native {
namespace {
using namespace engine::stripcache;
// 1.2.0416, hkNiTriStripsShape.cpp getChildShape(0x00915D00) and
// 915D2C..915DB1. NiTriStripsData.h and the destructor 719FA9..71A010.
// Cache only the offset of the exact three indices the game will read.
constexpr Id kStart = 0x00915D3F, kPoint = 0x00915DA1;
constexpr UInt8 kBefore[]{0x8b,0x40,0x20,0x89,0x54,0x24,0x2c};
constexpr UInt8 kAfter[]{0x8d,0x34,0x4e,0x0f,0xb7,0x0e};
constexpr Id kDtor = 0x00719F80;
struct Data {
	Id vtable;
	UInt8 pad[0x3c];
	UInt16 triangles, unused, strips, pad2;
	Id lengths, points;
};
static_assert(offsetof(Data, triangles) == 0x40 && offsetof(Data, strips) == 0x44);
static_assert(offsetof(Data, lengths) == 0x48 && offsetof(Data, points) == 0x4c);
static_assert(sizeof(Data) == 0x50);

Slot slots[128];
Slot& Bucket(Id data) { return slots[((data >> 4) * 2654435761u) >> 25]; }
bool check;
thread_local Id expectedPoint;
thread_local Recent recent;
std::atomic<Id> hits{}, compared{}, errors{};
std::atomic<Id> otherType{}, invalid{}, failed{}, vtable{}, num{}, count{};
void *setOriginal = nullptr, *replaceOriginal = nullptr;
using Update = void(__thiscall*)(Id,UInt16,Id,Id);

// Mutations may come from another thread.
// As in the original, geometry has to remain alive throughout getChildShape.
void __fastcall Destroy(Id data, Id) {
	Bucket(data).Invalidate();
	reinterpret_cast<void(__thiscall*)(Id)>(kDtor)(data);
}

void __fastcall Set(Id data, Id, UInt16 count, Id lengths, Id points) {
	Bucket(data).Invalidate();
	reinterpret_cast<Update>(setOriginal)(data, count, lengths, points);
}

void __fastcall Replace(Id data, Id, UInt16 count, Id lengths, Id points) {
	Bucket(data).Invalidate();
	reinterpret_cast<Update>(replaceOriginal)(data, count, lengths, points);
}

Id __fastcall Resolve(Id data, Id key) {
	const auto& d = *reinterpret_cast<const Data*>(data);
	if (d.vtable != 0x00A7F32C) {
		if (check) { ++otherType; vtable = d.vtable; }
		return Missing;
	}
	if (!d.lengths || !d.points || d.strips > MaxStrips) {
		if (check) ++invalid;
		return Missing;
	}
	const auto answer = Bucket(data).Locate(recent,data,d.lengths,d.points,
	    {reinterpret_cast<const UInt16*>(d.lengths),d.strips}, d.triangles, key & 0xfffff);
	if (answer == Missing) {
		if (check) { ++failed; num = d.strips; count = d.triangles; }
		return Missing;
	}
	hits.fetch_add(1, std::memory_order_relaxed);
	if (!check) return answer;
	expectedPoint = d.points + 2 * answer;
	return Missing;
}

void __fastcall Compare(Id actual) {
	if (!expectedPoint) return;
	if (expectedPoint != actual) ++errors;
	++compared;
	expectedPoint = 0;
}

Id walk = kStart + sizeof(kBefore), lookup = kPoint, resume = kPoint + sizeof(kAfter);

// EAX data, ECX shape key, EBX strip count, ESI first index. On a hit
// ESI stays at the start and ECX addresses the triangle across all strips.
// The original loop's temporaries are overwritten before their next read.
__declspec(naked) void Select() {
	__asm {
		cmp ebx, 8
		jb original
		push eax
		push ecx
		push edx
		mov edx, ecx
		mov ecx, eax
		call Resolve
		pop edx
		pop ecx
		cmp eax, -1
		je missed
		mov ecx, eax
		pop eax
		mov eax, [eax+20h]
		mov [esp+2ch], edx
		jmp dword ptr [lookup]
	missed:
		pop eax
	original:
		mov eax, [eax+20h]
		mov [esp+2ch], edx
		jmp dword ptr [walk]
	}
}

// Check mode only. ESI is the result of the actual engine walk.
__declspec(naked) void Observe() {
	__asm {
		lea esi, [esi+ecx*2]
		push eax
		push edx
		mov ecx, esi
		call Compare
		pop edx
		pop eax
		movzx ecx, word ptr [esi]
		jmp dword ptr [resume]
	}
}
}  // namespace

bool InstallHavok(UInt32 mode, LogFn log) {
	// NiTriStripsData.cpp SetStripArrays, Replace and deleting destructor.
	// E8 at 71A113 is the sole direct call of the destructor in this build.
	const Call destroy{0x0071A113,kDtor,reinterpret_cast<const void*>(&Destroy)};
	const UInt8 set[]{0x56,0x8b,0xf1,0x8b,0x06};
	const UInt8 replace[]{0x53,0x55,0x56,0x8b,0xf1};
	if (!destroy.Matches() || !Verify(kStart,kBefore,sizeof(kBefore)) || !Verify(kPoint,kAfter,sizeof(kAfter)) ||
	    !Verify(0x00719F40,set,sizeof(set)) || !Verify(0x0071A040,replace,sizeof(replace))) return false;
	check = mode == 1;
	// Invalidation hooks alone only forward to the original. Install the
	// lookup last, so a failed guard cannot leave a live unguarded cache.
	if (!InstallEntryDetour("strip lengths set",0x00719F40,set,sizeof(set),reinterpret_cast<const void*>(&Set),
	                        &setOriginal,log,DetourRole::Route) ||
	    !InstallEntryDetour("strip lengths replaced",0x0071A040,replace,sizeof(replace),reinterpret_cast<const void*>(&Replace),
	                        &replaceOriginal,log,DetourRole::Route) || !destroy.Write(true)) return false;
	if (check && !Jump(kPoint,kAfter,reinterpret_cast<const void*>(&Observe))) return false;
	return Jump(kStart,kBefore,reinterpret_cast<const void*>(&Select));
}

void LogHavok(LogFn log) {
	if (check) log("Strip check: %u other type (%08X), %u invalid, %u refused (%u strips, %u triangles)",
	    otherType.load(),vtable.load(),invalid.load(),failed.load(),num.load(),count.load());
	log("HavokStripCache: %u resolved, %u compared, %u mismatches",hits.load(),compared.load(),errors.load());
}
}  // namespace obng::plugin::native
