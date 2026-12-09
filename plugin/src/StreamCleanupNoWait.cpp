#include "StreamCleanupNoWait.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "Memory.h"
#include "StepHooks.h"
#include "engine/streaming/StreamCleanupLogic.h"

namespace obng::plugin {

namespace {

namespace sc = obng::engine::streaming::cleanup;

// Read 2026-12-09 in Oblivion.exe 1.2.416 (objdump; tes4decomp NiStream.cpp:139, :274, NiStream.h:244):
//   NiStream::RemoveAllObjects 0x00712930: push esi; push 0x00B3FC00; mov esi,ecx; call [0x00A2806C] (enter);
//     GetCurrentThreadId; inc [0x00B3FC7C]; lea ecx,[esi+0x204]; mov [0x00B3FC78],eax; call 0x008BCC50
//     (NiTLargeArray<NiPointer<NiObject>>::RemoveAll); dec [0x00B3FC7C], at zero [0x00B3FC78] = 0; leave.
//   NiStream::~NiStream 0x00713C60: ... 0x00713CBD push 0x00B3FC00; 0x00713CC2 call [0x00A2806C]; the same
//     RemoveAll of [esi+0x204] with EBP = ESI+0x204; leave at 0x00713D02; 0x00713D08 goes on with ESI the stream
//     and EBP the array (read again at 0x00713DAD).
//   The array: +0x04 its pointers, +0x0C the size the loop runs to, +0x10 the effective size; RemoveAll lets go of
//     each (InterlockedDecrement of the object's +4, at zero the vtable's slot 0 with 1), zeroes the slot and both
//     sizes.
constexpr UInt32 kRemoveAllObjects = 0x00712930;
constexpr UInt8 kRemoveAllObjectsBytes[] = {0x56, 0x68, 0x00, 0xFC, 0xB3, 0x00};
constexpr UInt32 kDestructorEnter = 0x00713CC2;
constexpr UInt8 kDestructorEnterBytes[] = {0xFF, 0x15, 0x6C, 0x80, 0xA2, 0x00};
constexpr UInt32 kDestructorAfterLock = 0x00713D08;
constexpr UInt32 kEnterSlot = 0x00A2806C;
constexpr UInt32 kSection = 0x00B3FC00, kSectionOwner = 0x00B3FC78, kSectionCount = 0x00B3FC7C;
constexpr UInt32 kTopObjects = 0x204, kArrayPointers = 0x04, kArraySize = 0x0C, kArrayEffective = 0x10;
constexpr UInt32 kRefCount = 0x04;
//   NiStream::LoadStream 0x00714390, its end (FreeLoadData 0x007135C0 written out): 0x00714618 push 0x00B3FC00;
//     0x0071461D call [0x00A2806C]; the holder's note; lea ecx,[esi+0x1EC]; call 0x008BCC50 (RemoveAll of the list
//     of all objects read, the same array type); [esi+0x22C], [esi+0x23C], [esi+0x230], [esi+0x240] = EBP (zero: the
//     same register clears the lock's holder at 0x00714664); leave at 0x0071466F; 0x00714675 pop edi; pop ebp;
//     pop ebx; mov al,1; pop esi; ret.
constexpr UInt32 kLoadEndEnter = 0x0071461D;
constexpr UInt32 kLoadEndAfterLock = 0x00714675;
constexpr UInt32 kAllObjects = 0x1EC;
constexpr UInt32 kLoadEndZeroed[] = {0x22C, 0x23C, 0x230, 0x240};
//   NiSourceTexture::PostLinkObject 0x007203F0, __thiscall(texture, NiStream&), RET 4: cmp byte ptr [0x00B256CC],0
//     (ms_bPreload); with it set: enter 0x00B3FC00, the virtual CreateRendererData (vtable +0x5C), leave.
//   NiSourceTexture::CreateRendererData 0x00701C00: with the renderer [0x00B3F928] there and the texture's renderer
//     data [texture+0x24] not null it does nothing and answers true (0x00701C11 cmp dword ptr [esi+0x24],0; jne
//     0x00701C44).
constexpr UInt32 kPostLinkObject = 0x007203F0;
constexpr UInt8 kPostLinkObjectBytes[] = {0x80, 0x3D, 0xCC, 0x56, 0xB2, 0x00, 0x00};
constexpr UInt32 kCreateRendererData = 0x00701C00, kCreateRendererDataSlot = 0x5C;
constexpr UInt32 kTextureRendererData = 0x24;
constexpr UInt32 kRenderer = 0x00B3F928;

using RemoveAllObjectsFn = void(__thiscall*)(void* stream);
using DeleteFn = void(__thiscall*)(void* object, UInt32 flags);
using PostLinkObjectFn = void(__thiscall*)(void* texture, void* stream);

LogFn g_log = nullptr;
bool g_on = false;
void* g_originalRemoveAllObjects = nullptr;
void* g_originalPostLinkObject = nullptr;
volatile DWORD g_mainThread = 0;
sc::Kept g_kept;  // the main thread's alone
sc::Kept g_textures;  // textures whose link waits for the lock: a reference each, the main thread's alone
SRWLOCK g_lock = SRWLOCK_INIT;  // the counts
sc::Counts g_counts;

CRITICAL_SECTION* Section() { return reinterpret_cast<CRITICAL_SECTION*>(static_cast<std::uintptr_t>(kSection)); }

UInt32 Read32(const UInt8* at) {
	UInt32 value;
	std::memcpy(&value, at, sizeof(value));
	return value;
}

void Count(std::uint64_t sc::Counts::* field, std::uint64_t by = 1) {
	AcquireSRWLockExclusive(&g_lock);
	g_counts.*field += by;
	ReleaseSRWLockExclusive(&g_lock);
}

// A stream's top objects on the main thread while another thread holds the lock: true when the locked part can be
// passed over - the objects are kept for a later frame, or there were none.
bool PassLock(UInt8* stream, std::uint64_t sc::Counts::* seen, UInt32 arrayOffset = kTopObjects) {
	Count(seen);
	const bool free = TryEnterCriticalSection(Section()) != 0;
	if (free) {
		LeaveCriticalSection(Section());
	}
	UInt8* array = stream + arrayOffset;
	const UInt32 size = Read32(array + kArraySize);
	void** pointers = reinterpret_cast<void**>(static_cast<std::uintptr_t>(Read32(array + kArrayPointers)));
	std::size_t objects = 0;
	for (UInt32 i = 0; pointers != nullptr && i < size; ++i) {
		objects += pointers[i] != nullptr ? 1 : 0;
	}
	switch (sc::Decide(free, objects, g_kept.Size())) {
	case sc::Destructor::OwnWay:
		Count(free ? &sc::Counts::free : &sc::Counts::noRoom);
		return false;
	case sc::Destructor::Skip:
		Count(&sc::Counts::nothing);
		break;
	case sc::Destructor::Defer:
		for (UInt32 i = 0; i < size; ++i) {
			if (pointers[i] != nullptr) {
				g_kept.Add(reinterpret_cast<std::uintptr_t>(pointers[i]));
				pointers[i] = nullptr;
			}
		}
		Count(&sc::Counts::deferred);
		break;
	}
	const UInt32 zero = 0;  // as RemoveAll leaves the array
	std::memcpy(array + kArraySize, &zero, sizeof(zero));
	std::memcpy(array + kArrayEffective, &zero, sizeof(zero));
	return true;
}

bool OnMainThread() { return g_mainThread != 0 && GetCurrentThreadId() == g_mainThread; }

void __fastcall RemoveAllObjects(UInt8* stream, void* /*edx*/) {
	if (Read32(stream + kTopObjects + kArraySize) == 0) {
		Count(&sc::Counts::emptySkips);
		return;
	}
	if (OnMainThread() && PassLock(stream, &sc::Counts::removes)) {
		return;
	}
	Count(&sc::Counts::ownWay);
	reinterpret_cast<RemoveAllObjectsFn>(g_originalRemoveAllObjects)(stream);
}

// The destructor's enter, asked first: 0 - enter as the game does; 1 - the locked part is passed over.
UInt32 __stdcall DestructorEnter(UInt8* stream) {
	return OnMainThread() && PassLock(stream, &sc::Counts::destructors) ? 1u : 0u;
}

// The load's end, asked first: 0 - enter as the game does; 1 - the locked part is passed over (the list emptied
// into the kept ones, the four fields cleared as the locked part clears them).
UInt32 __stdcall LoadEndEnter(UInt8* stream) {
	if (!OnMainThread() || !PassLock(stream, &sc::Counts::loadEnds, kAllObjects)) {
		return 0;
	}
	const UInt32 zero = 0;
	for (const UInt32 offset : kLoadEndZeroed) {
		std::memcpy(stream + offset, &zero, sizeof(zero));
	}
	return 1;
}

// A texture that has its renderer data already: CreateRendererData would do nothing under the lock (its own
// class's, not a derived one's), so the lock is not taken. Copies made on the main thread link the textures the
// model already shares.
void __fastcall PostLinkObject(UInt8* texture, void* /*edx*/, void* stream) {
	const UInt32 vtable = Read32(texture);
	if (Read32(texture + kTextureRendererData) != 0 && Read32(reinterpret_cast<const UInt8*>(static_cast<std::uintptr_t>(kRenderer))) != 0
	    && Read32(reinterpret_cast<const UInt8*>(static_cast<std::uintptr_t>(vtable + kCreateRendererDataSlot))) == kCreateRendererData) {
		Count(&sc::Counts::texturesMade);
		return;
	}
	if (!OnMainThread()) {
		Count(&sc::Counts::texturesOther);
		reinterpret_cast<PostLinkObjectFn>(g_originalPostLinkObject)(texture, stream);
		return;
	}
	// The main thread, the texture not made yet: with the lock held by another thread the link is kept for a later
	// frame (the texture holds a reference of ours till then); drawn before that, the renderer makes it itself.
	const bool free = TryEnterCriticalSection(Section()) != 0;
	if (free) {
		LeaveCriticalSection(Section());
	}
	if (!free && g_textures.Add(reinterpret_cast<std::uintptr_t>(texture))) {
		InterlockedIncrement(reinterpret_cast<LONG volatile*>(texture + kRefCount));
		Count(&sc::Counts::texturesLater);
		return;
	}
	Count(&sc::Counts::texturesOnMain);
	reinterpret_cast<PostLinkObjectFn>(g_originalPostLinkObject)(texture, stream);
}

void LetGo(UInt8* object) {
	if (InterlockedDecrement(reinterpret_cast<LONG volatile*>(object + kRefCount)) == 0) {
		const DeleteFn destroy = reinterpret_cast<DeleteFn>(static_cast<std::uintptr_t>(Read32(reinterpret_cast<const UInt8*>(static_cast<std::uintptr_t>(Read32(object))))));
		destroy(object, 1);
	}
}

// One kept texture a frame, when the lock is free: the game's own link (the stream is not read by it).
void LinkKeptTexture() {
	if (g_textures.Size() == 0) {
		return;
	}
	if (TryEnterCriticalSection(Section()) == 0) {
		Count(&sc::Counts::busyFrames);
		return;
	}
	LeaveCriticalSection(Section());
	UInt8* texture = reinterpret_cast<UInt8*>(g_textures.At(g_textures.Size() - 1));
	g_textures.DropLast();
	reinterpret_cast<PostLinkObjectFn>(g_originalPostLinkObject)(texture, nullptr);
	LetGo(texture);
	Count(&sc::Counts::texturesLinkedLater);
}

// Each frame on the main thread: the kept objects are let go of under the lock, when it is free.
void Step() {
	if (g_mainThread == 0) {
		g_mainThread = GetCurrentThreadId();
	}
	LinkKeptTexture();
	if (g_kept.Size() == 0) {
		return;
	}
	if (TryEnterCriticalSection(Section()) == 0) {
		Count(&sc::Counts::busyFrames);
		return;
	}
	LONG* owner = reinterpret_cast<LONG*>(static_cast<std::uintptr_t>(kSectionOwner));
	LONG* count = reinterpret_cast<LONG*>(static_cast<std::uintptr_t>(kSectionCount));
	*count += 1;  // the lock's own note of its holder, as the game's code keeps it
	*owner = static_cast<LONG>(GetCurrentThreadId());
	const std::size_t kept = g_kept.Size();
	for (std::size_t i = 0; i < kept; ++i) {
		LetGo(reinterpret_cast<UInt8*>(g_kept.At(i)));
	}
	g_kept.Clear();
	*count -= 1;
	if (*count == 0) {
		*owner = 0;
	}
	LeaveCriticalSection(Section());
	Count(&sc::Counts::released, kept);
}

void Rel32(UInt8* code, UInt32& at, UInt32 base, UInt32 target) {
	const UInt32 value = target - (base + at + 4);
	std::memcpy(code + at, &value, 4);
	at += 4;
}

// Called in place of the destructor's enter (the section is on the stack, the return address above it):
//   push esi; call DestructorEnter; test eax,eax; jnz skip; jmp [0x00A2806C]
//   skip: add esp,8; lea ebp,[esi+0x204]; jmp 0x00713D08
// The load's end the same way, without the lea: skip: add esp,8; jmp 0x00714675.
bool BuildLoadEndThunk(UInt32* thunkAddress) {
	UInt8* code = static_cast<UInt8*>(AllocExecutable(48));
	if (code == nullptr) {
		return false;
	}
	const UInt32 base = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(code));
	UInt32 at = 0;
	code[at++] = 0x56;
	code[at++] = 0xE8;
	Rel32(code, at, base, static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&LoadEndEnter)));
	const UInt8 decide[] = {0x85, 0xC0, 0x75, 0x06, 0xFF, 0x25};  // test eax,eax; jnz +6; jmp [slot]
	std::memcpy(code + at, decide, sizeof(decide));
	at += sizeof(decide);
	std::memcpy(code + at, &kEnterSlot, 4);
	at += 4;
	const UInt8 skip[] = {0x83, 0xC4, 0x08, 0xE9};  // add esp,8; jmp
	std::memcpy(code + at, skip, sizeof(skip));
	at += sizeof(skip);
	Rel32(code, at, base, kLoadEndAfterLock);
	*thunkAddress = base;
	return true;
}

bool BuildThunk(UInt32* thunkAddress) {
	UInt8* code = static_cast<UInt8*>(AllocExecutable(48));
	if (code == nullptr) {
		return false;
	}
	const UInt32 base = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(code));
	UInt32 at = 0;
	code[at++] = 0x56;
	code[at++] = 0xE8;
	Rel32(code, at, base, static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&DestructorEnter)));
	const UInt8 decide[] = {0x85, 0xC0, 0x75, 0x06, 0xFF, 0x25};  // test eax,eax; jnz +6; jmp [slot]
	std::memcpy(code + at, decide, sizeof(decide));
	at += sizeof(decide);
	std::memcpy(code + at, &kEnterSlot, 4);
	at += 4;
	const UInt8 skip[] = {0x83, 0xC4, 0x08, 0x8D, 0xAE, 0x04, 0x02, 0x00, 0x00, 0xE9};  // add esp,8; lea ebp,[esi+0x204]; jmp
	std::memcpy(code + at, skip, sizeof(skip));
	at += sizeof(skip);
	Rel32(code, at, base, kDestructorAfterLock);
	*thunkAddress = base;
	return true;
}

}  // namespace

void InstallStreamCleanupNoWait(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	g_log = log;
	if (GetPrivateProfileIntA("Route", "StreamCleanupNoWait", 0, iniPath) != 2) {
		return;
	}
	if (!Verify(kDestructorEnter, kDestructorEnterBytes, sizeof(kDestructorEnterBytes))) {
		char found[64];
		DescribeBytes(kDestructorEnter, found, sizeof(found));
		log("Route: stream cleanup no wait - not installed: 0x%08X holds %s, not the destructor's enter call", kDestructorEnter, found);
		return;
	}
	UInt32 thunk = 0;
	if (!AddStepHook(&Step, "the stream cleanup's later release", log) || !BuildThunk(&thunk)) {
		log("Route: stream cleanup no wait - not installed: no step hook or no memory for the thunk");
		return;
	}
	if (!InstallEntryDetour("NiStream::RemoveAllObjects 0x00712930 (stream cleanup no wait)", kRemoveAllObjects, kRemoveAllObjectsBytes,
	                        sizeof(kRemoveAllObjectsBytes), reinterpret_cast<const void*>(&RemoveAllObjects), &g_originalRemoveAllObjects, log, DetourRole::Route)) {
		return;
	}
	InstallEntryDetour("NiSourceTexture::PostLinkObject 0x007203F0 (stream cleanup no wait)", kPostLinkObject, kPostLinkObjectBytes,
	                   sizeof(kPostLinkObjectBytes), reinterpret_cast<const void*>(&PostLinkObject), &g_originalPostLinkObject, log, DetourRole::Route);
	UInt8 patch[sizeof(kDestructorEnterBytes)] = {0xE8, 0, 0, 0, 0, 0x90};
	const UInt32 relative = thunk - (kDestructorEnter + 5);
	std::memcpy(patch + 1, &relative, 4);
	if (!SafeWrite(kDestructorEnter, patch, sizeof(patch))) {
		log("Route: stream cleanup no wait - the destructor's call at 0x%08X not written; only the empty streams pass the lock", kDestructorEnter);
	}
	UInt32 loadEndThunk = 0;
	if (Verify(kLoadEndEnter, kDestructorEnterBytes, sizeof(kDestructorEnterBytes)) && BuildLoadEndThunk(&loadEndThunk)) {
		const UInt32 loadEndRelative = loadEndThunk - (kLoadEndEnter + 5);
		std::memcpy(patch + 1, &loadEndRelative, 4);
		if (!SafeWrite(kLoadEndEnter, patch, sizeof(patch))) {
			log("Route: stream cleanup no wait - the load end's call at 0x%08X not written; a load's end waits as in the game", kLoadEndEnter);
		}
	} else {
		log("Route: stream cleanup no wait - 0x%08X is not the load end's enter call; a load's end waits as in the game", kLoadEndEnter);
	}
	g_on = true;
	log("Route: stream cleanup no wait - on: a stream without top objects does not take the cleanup lock 0x%08X, a destructor on the main thread does "
	    "not wait for it (thunk at 0x%08X)", kSection, thunk);
}

void LogStreamCleanupNoWaitSummary() {
	if (!g_on || g_log == nullptr) {
		return;
	}
	AcquireSRWLockExclusive(&g_lock);
	const sc::Counts c = g_counts;
	ReleaseSRWLockExclusive(&g_lock);
	g_log("Route: stream cleanup no wait (on) - since the start: RemoveAllObjects %llu with nothing to remove (the lock not taken), %llu the game's way; "
	      "on the main thread %llu removes with objects, %llu destructors and %llu load ends: %llu found the lock free, %llu kept their objects for later, %llu had none, "
	      "%llu waited for want of room; %llu objects let go of later, %llu frames found the lock held then; textures linked: %llu had their "
	      "renderer data (the lock not taken), %llu made under the lock on the main thread, %llu on others, %llu kept for a later frame (%llu linked then)",
	      c.emptySkips, c.ownWay, c.removes, c.destructors, c.loadEnds, c.free, c.deferred, c.nothing, c.noRoom, c.released, c.busyFrames, c.texturesMade,
	      c.texturesOnMain, c.texturesOther, c.texturesLater, c.texturesLinkedLater);
}

}  // namespace obng::plugin
