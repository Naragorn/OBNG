#include "BodyJoin.h"

#include <windows.h>
#include <atomic>
#include <cstring>
#include <mutex>
#include <string>

#include "Memory.h"
#include "engine/io/NifJoin.h"
#include "engine/loading/BodyJoinLogic.h"

namespace obng::plugin {
namespace {
namespace bj = engine::loading::bodyjoin;
namespace nif = engine::nif;

// 1.2.0416. Every site below is an E8 call whose five bytes are checked; what each called function takes was read
// at the call and at the function's end, and agrees with tes4decomp's names and signatures (given behind them).
struct Site {
	UInt32 at, target;
};
// ModelLoader::QueueCreatureParts 0x0043CDE0 -> QueueModelList, thiscall, 5 arguments.
constexpr Site kQueue{0x0043CE95, 0x0043BC20};
// QueuedModel::Run 0x00439400 -> BSStream::Load, thiscall (name, file).
constexpr Site kRead{0x00439517, 0x006F9980};
// TESObjectREFR::ReplaceModel 0x004E1580, a creature's part: the list (ECX + 4), EBP = the reference.
constexpr Site kList{0x004E16A2, 0x006899C0};
// The same loop -> ModelLoader::LoadFile, thiscall (path, marker, lod, prepare).
constexpr Site kPart{0x004E172F, 0x00439EB0};
// TESCreature::UnClone3D 0x0051C8C0, behind the release of its parts -> TESObject::UnClone3D, thiscall (reference).
constexpr Site kRelease{0x0051C95E, 0x004B3210};

// ModelLoader::QueueModel, thiscall, 9 arguments, RET 24h; the task comes back through the first.
constexpr UInt32 kQueueModel = 0x0043B5E0;
constexpr UInt8 kQueueModelStart[] = {0x6a, 0xff, 0x68, 0xd4, 0xca, 0x9a, 0x00};
// ModelLoader::FindModel, thiscall (name): the model or null, no reference taken.
constexpr UInt32 kFindModel = 0x00434820;
constexpr UInt8 kFindModelStart[] = {0x51, 0x8b, 0x09, 0x8d, 0x14, 0x24, 0x52};
// ModelLoader::ReleaseModel, thiscall (name, remove when unused, count); as TESCreature::UnClone3D calls it.
constexpr UInt32 kReleaseModel = 0x004384E0;
constexpr UInt8 kReleaseModelStart[] = {0x51, 0x56, 0x57, 0x8b, 0x7c, 0x24, 0x10};
// NiStream::Load(char*, SInt32) and, as BSStream::Load does before it (0x006F99AA - 0x006F99CC), the file's name at
// +E0h (104h bytes) and NiSearchPath::SetReferencePath on the object at +1E8h.
constexpr UInt32 kLoadMemory = 0x00712070, kSetReference = 0x00747930;
constexpr UInt8 kLoadMemoryStart[] = {0x6a, 0xff, 0x68, 0x78, 0x9b, 0x9c, 0x00};
constexpr UInt8 kSetReferenceStart[] = {0x81, 0xec, 0x08, 0x04, 0x00, 0x00};
constexpr UInt32 kName = 0xe0, kNameSize = 0x104, kSearchPath = 0x1e8;
constexpr UInt32 kLoader = 0x00B33A1C;  // the ModelLoader, as every site above reads it

struct FileNode {  // BSSimpleList<const char*>
	const char* file;
	const FileNode* next;
};
struct Task {
	void* const* vtable;
	UInt32 unknown04;
	volatile LONG references;
};
using QueueList = void(__thiscall*)(void*, const FileNode*, void*, UInt32, void*, const char*);
using QueueModel = Task**(__thiscall*)(void*, Task**, const char*, void*, UInt32, void*, UInt32, UInt32, UInt32, UInt32);
using FindModel = void*(__thiscall*)(void*, const char*);
using ReleaseModel = void(__thiscall*)(void*, const char*, UInt32, SInt32);
using Read = bool(__thiscall*)(void*, const char*, void*);
using LoadMemory = bool(__thiscall*)(void*, const void*, SInt32);
using SetReference = void(__thiscall*)(void*, const char*);
using LoadFile = void*(__thiscall*)(void*, const char*, UInt32, UInt32, UInt32);
using UnClone = void(__thiscall*)(void*, UInt32);
using Delete = void(__thiscall*)(Task*, UInt32);

template <typename F> F At(UInt32 address) { return reinterpret_cast<F>(address); }
void* Loader() { return *reinterpret_cast<void**>(kLoader); }

LogFn g_log = nullptr;
UInt32 g_mode = 0;
constexpr UInt32 kMiddlePriority = 3;  // IO_TASK_PRIORITY_MID

// The game's main thread and its loader both come here. Nothing of the game's that could wait runs under the lock.
std::mutex g_lock;
bj::Looks g_looks;
bj::Holders g_holders;

struct Creature {
	bj::Walk walk;
	const FileNode* files = nullptr;
	UInt32 reference = 0;
	bool asked = false;
};
thread_local Creature t_creature;

std::atomic<unsigned> g_made{}, g_refused{}, g_missing{}, g_errors{}, g_given{}, g_late{}, g_shapes{}, g_shapesNow{}, g_draws{}, g_drawsNow{};
std::atomic<long long> g_ticks{}, g_longest{};

double Ms(long long ticks) {
	LARGE_INTEGER rate;
	QueryPerformanceFrequency(&rate);
	return 1000.0 * static_cast<double>(ticks) / static_cast<double>(rate.QuadPart);
}

bool Wants(std::string_view name) {
	std::lock_guard lock(g_lock);
	return g_looks.Wants(name);
}

void Keep(std::string_view name, const nif::Bytes& bytes) {
	try {
		auto copy = bytes;
		std::lock_guard lock(g_lock);
		g_looks.Keep(name, std::move(copy));
	} catch (...) {
		++g_errors;
	}
}

bj::Look* AskLook(std::string_view folder, const FileNode* files) {
	std::vector<std::string_view> names;
	for (auto* n = files; n && n->file; n = n->next) names.push_back(n->file);
	return g_looks.Ask(folder, names);
}

// Asks the game's loader for the look's model. With a parent the creature waits for it, as for its parts.
void Request(const std::string& name, UInt32 priority, void* parent) {
	Task* task = nullptr;
	At<QueueModel>(kQueueModel)(Loader(), &task, name.c_str(), nullptr, priority, parent, 0, 0, 1, 0);
	if (task && !InterlockedDecrement(&task->references)) reinterpret_cast<Delete>(task->vtable[0])(task, 1);
}

void __fastcall QueueParts(void* loader, void*, const FileNode* files, void* textures, UInt32 priority, void* parent, const char* folder) {
	std::string name;
	try {
		if (files && folder) {
			std::lock_guard lock(g_lock);  // before the parts are read: only wanted ones are kept
			const auto* look = AskLook(folder, files);
			if (look && look->state != bj::State::Refused) name = look->name;
		}
	} catch (...) {
		++g_errors;
	}
	At<QueueList>(kQueue.target)(loader, files, textures, priority, parent, folder);
	if (!name.empty()) Request(name, priority, parent);
}

// On the game's loader thread.
nif::join::Joined Make(const std::string& name) {
	std::vector<bj::Kept> parts;
	std::string first;
	{
		std::lock_guard lock(g_lock);
		const auto* look = g_looks.Named(name);
		if (!look || look->state == bj::State::Refused) return {};
		parts = g_looks.Parts(*look);
		first = look->parts.front();
	}
	if (parts.empty()) {
		++g_missing;
		return {};
	}
	LARGE_INTEGER from, to;
	QueryPerformanceCounter(&from);
	std::vector<nif::View> views;
	for (const auto& p : parts) views.push_back(*p);
	auto out = nif::join::Join(views);
	QueryPerformanceCounter(&to);
	const auto took = to.QuadPart - from.QuadPart;
	g_ticks += took;
	if (took > g_longest) g_longest = took;
	if (out.bytes.empty()) {
		++g_refused;
		std::lock_guard lock(g_lock);
		g_looks.Named(name)->state = bj::State::Refused;
		return out;
	}
	g_log("BodyJoin: %s and %u more parts, %u shapes with %u draws become %u with %u (%u vertices, %.2f ms)", first.c_str(),
	      static_cast<unsigned>(parts.size() - 1), out.shapesBefore, out.drawsBefore, out.shapesAfter, out.drawsAfter, out.vertices, Ms(took));
	return out;
}

bool __fastcall ReadModel(void* stream, void*, const char* path, void* file) {
	const auto original = At<Read>(kRead.target);
	if (file || !path) return original(stream, path, file);
	std::string name;
	nif::join::Joined made;
	try {
		name = bj::Normal(path);
		if (!name.starts_with(bj::Folder)) return original(stream, path, file);
		made = Make(name);
	} catch (...) {
		++g_errors;
		return false;
	}
	if (made.bytes.empty()) return false;
	auto* own = static_cast<char*>(stream);
	strcpy_s(own + kName, kNameSize, path);
	At<SetReference>(kSetReference)(*reinterpret_cast<void**>(own + kSearchPath), own + kName);
	const bool loaded = At<LoadMemory>(kLoadMemory)(stream, made.bytes.data(), static_cast<SInt32>(made.bytes.size()));
	std::lock_guard lock(g_lock);
	auto* look = g_looks.Named(name);
	look->state = loaded ? bj::State::Ready : bj::State::Refused;
	look->covered = std::move(made.covered);
	if (!loaded) {
		++g_refused;
		return false;
	}
	++g_made;
	g_shapes += made.shapesBefore; g_shapesNow += made.shapesAfter; g_draws += made.drawsBefore; g_drawsNow += made.drawsAfter;
	return true;
}

void __cdecl BeginCreature(const FileNode* files, UInt32 reference) {
	t_creature = {};
	t_creature.files = files;
	t_creature.reference = reference;
}

// Stands for 0x006899C0 (lea eax,[ecx+4]; ret) and notes the list and the reference on the way.
__declspec(naked) void ListThunk() {
	__asm {
		add ecx, 4
		push ecx
		push ebp
		push ecx
		call BeginCreature
		add esp, 8
		pop eax
		ret
	}
}

// Nothing when the creature gets the part itself.
void* Joined(const std::string& name, UInt32 marker, UInt32 lod, UInt32 prepare) {
	if (g_mode != 2) return nullptr;
	// Asked first: LoadFile would read a missing one here, on the main thread.
	if (!At<FindModel>(kFindModel)(Loader(), name.c_str())) return nullptr;
	return At<LoadFile>(kPart.target)(Loader(), name.c_str(), marker, lod, prepare);
}

// What the creature gets for this part; for Joined the model's name.
bj::Hand Next(Creature& c, const char* path, std::string& name) {
	std::lock_guard lock(g_lock);
	if (!c.asked) {
		c.asked = true;
		const std::string_view whole(path);
		c.walk.Begin(AskLook(whole.substr(0, whole.rfind('\\') + 1), c.files));
	}
	const auto hand = c.walk.Next(path);
	if (hand == bj::Hand::Joined) name = c.walk.Of()->name;
	return hand;
}

// The model's name when this was the last part and the creature went without it.
std::string Late(const Creature& c) {
	std::lock_guard lock(g_lock);
	if (!c.walk.Without()) return {};
	const auto* look = c.walk.Of();
	return look->state == bj::State::Wanted || (look->state == bj::State::Ready && g_mode == 2) ? look->name : std::string();
}

void* __fastcall LoadPart(void* loader, void*, const char* path, UInt32 marker, UInt32 lod, UInt32 prepare) {
	auto& c = t_creature;
	std::string name, late;
	auto hand = bj::Hand::Original;
	void* joined = nullptr;
	try {
		hand = Next(c, path, name);
		if (hand == bj::Hand::Joined) {
			joined = Joined(name, marker, lod, prepare);
			if (joined) {
				std::lock_guard lock(g_lock);
				g_holders.Take(c.reference, name);
			} else {
				c.walk.Failed();
				hand = bj::Hand::Original;
			}
		}
		late = Late(c);
	} catch (...) {
		++g_errors;
	}
	// Asked for in every case: the game gives each part of the list back when the creature goes.
	void* part = At<LoadFile>(kPart.target)(loader, path, marker, lod, prepare);
	if (!late.empty()) {
		// Not queued before, as for a creature made on the spot, or dropped since.
		++g_late;
		Request(late, kMiddlePriority, nullptr);
	}
	if (hand == bj::Hand::Joined) ++g_given;
	return hand == bj::Hand::Original ? part : joined;
}

void __fastcall Release(void* creature, void*, UInt32 reference) {
	bj::Holders::Held held;
	try {
		std::lock_guard lock(g_lock);
		held = g_holders.Release(reference);
	} catch (...) {
		++g_errors;
	}
	for (const auto& [name, count] : held) At<ReleaseModel>(kReleaseModel)(Loader(), name.c_str(), 1, static_cast<SInt32>(count));
	At<UnClone>(kRelease.target)(creature, reference);
}

void CallBytes(const Site& site, UInt32 target, UInt8 (&bytes)[5]) {
	bytes[0] = 0xe8;
	const UInt32 relative = target - (site.at + 5);
	std::memcpy(bytes + 1, &relative, sizeof(relative));
}

bool Untouched(const Site& site) {
	UInt8 bytes[5];
	CallBytes(site, site.target, bytes);
	return Verify(site.at, bytes, sizeof(bytes));
}

template <typename F> bool Point(const Site& site, F* target) {
	UInt8 bytes[5];
	CallBytes(site, reinterpret_cast<UInt32>(target), bytes);
	return SafeWrite(site.at, bytes, sizeof(bytes));
}

UInt32 ModeOf(const char* ini) {
	const auto n = GetPrivateProfileIntA("Route", "JoinBodies", 0, ini);
	return n == 1 || n == 2 ? static_cast<UInt32>(n) : 0;
}
}  // namespace

ModelBytesKeeper BodyJoinKeeper(const char* ini) {
	return ini && ModeOf(ini) ? ModelBytesKeeper{&Wants, &Keep} : ModelBytesKeeper{};
}

void InstallBodyJoin(const char* ini, LogFn log) {
	if (g_log || !ModeOf(ini)) return;
	const bool known = Untouched(kQueue) && Untouched(kRead) && Untouched(kList) && Untouched(kPart) && Untouched(kRelease) &&
	                   Verify(kQueueModel, kQueueModelStart, sizeof(kQueueModelStart)) &&
	                   Verify(kFindModel, kFindModelStart, sizeof(kFindModelStart)) &&
	                   Verify(kReleaseModel, kReleaseModelStart, sizeof(kReleaseModelStart)) &&
	                   Verify(kLoadMemory, kLoadMemoryStart, sizeof(kLoadMemoryStart)) &&
	                   Verify(kSetReference, kSetReferenceStart, sizeof(kSetReferenceStart));
	if (!known) {
		log("BodyJoin: unknown code or another plugin's hook, creatures keep their parts");
		return;
	}
	g_log = log;
	g_mode = ModeOf(ini);
	// The giving back and the reading first, the asking last: a hook that fails leaves the ones before it idle.
	const bool placed = Point(kRelease, &Release) && Point(kRead, &ReadModel) && Point(kList, &ListThunk) && Point(kPart, &LoadPart) &&
	                    Point(kQueue, &QueueParts);
	if (!placed) g_mode = 1;
	log("BodyJoin: %s", !placed ? "a hook could not be written, creatures keep their parts" : g_mode == 2 ? "on" : "counting only");
}

void LogBodyJoin() {
	if (!g_log) return;
	std::size_t looks, bytes, holders;
	{
		std::lock_guard lock(g_lock);
		looks = g_looks.Count(); bytes = g_looks.KeptBytes(); holders = g_holders.Count();
	}
	g_log("BodyJoin: since the start %u looks asked, %u models made (%u shapes with %u draws became %u with %u), %u refused, %u without all "
	      "parts, %u asked late, %u errors; given to %u creatures, %u hold one now; %.1f ms in all, longest %.2f ms, %u KB of parts kept",
	      static_cast<unsigned>(looks), g_made.load(), g_shapes.load(), g_draws.load(), g_shapesNow.load(), g_drawsNow.load(), g_refused.load(),
	      g_missing.load(), g_late.load(), g_errors.load(), g_given.load(), static_cast<unsigned>(holders), Ms(g_ticks.load()), Ms(g_longest.load()),
	      static_cast<unsigned>(bytes / 1024));
}
}  // namespace obng::plugin
