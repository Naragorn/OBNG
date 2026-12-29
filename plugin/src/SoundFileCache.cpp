#include "SoundFileCache.h"

#include <windows.h>

#include <mmsystem.h>

#include <intrin.h>
#include <cstddef>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "BirdSoundProbe.h"
#include "Memory.h"
#include "engine/sound/BirdPreloadLogic.h"
#include "engine/sound/SoundOpenLogic.h"

namespace obng::plugin {

namespace {

namespace birds = obng::engine::sound::birds;
namespace sfc = obng::engine::sound::file_cache;

static_assert(offsetof(MMIOINFO, lDiskOffset) == sfc::kDiskOffset, "MMIOINFO::lDiskOffset as the game's procedure writes it");
static_assert(offsetof(MMIOINFO, adwInfo) == sfc::kInfo, "MMIOINFO::adwInfo[0], the game's file");

constexpr const char* kPickName = "the sound folder's pick 0x006A9CD0 (sound file cache)";
// __stdcall(char* path) -> al, RET 4 (read 2026-11-20): "<path>*.wav" listed, one name copied over the path.
constexpr UInt32 kPick = 0x006A9CD0;
constexpr UInt8 kPickBytes[] = {0x81, 0xEC, 0x08, 0x01, 0x00, 0x00};  // sub esp, 0x108 (read)
constexpr UInt32 kLister = 0x00431970;           // __cdecl(pattern, folder, 8, 0) -> the list's head: {name, next}
constexpr UInt32 kRandom = 0x0047DF80;           // __cdecl(seed) -> rand()
constexpr UInt32 kFree = 0x00401F20;             // __cdecl(pointer), the game's allocator
constexpr UInt32 kListClear = 0x004526E0;        // __thiscall(head): frees the nodes after the head
constexpr UInt32 kInvalidateOlderFiles = 0x00B04460;  // bInvalidateOlderFiles; without it 0x006A9CD0 lists another way
constexpr char kPattern[] = "*.wav";             // the six bytes at 0x00A5215C
constexpr UInt32 kChunk = 0x10000;
constexpr unsigned kMismatchLines = 20;

using ProcedureFn = LRESULT(__stdcall*)(LPSTR info, UINT message, LPARAM first, LPARAM second);
using PickFn = bool(__stdcall*)(char* path);
using ListerFn = void*(__cdecl*)(const char* pattern, const char* folder, UInt32 flags, UInt32 zero);
using RandomFn = int(__cdecl*)(int seed);
using FreeFn = void(__cdecl*)(void* pointer);
using ListClearFn = void(__thiscall*)(void* head);

struct Node {
	char* name;
	Node* next;
};

// One file of ours open in mmio, at adwInfo[1]. In the check the game's file is open beside it (adwInfo[0]).
using Open = sfc::Reader;

birds::Mode g_birds = birds::Mode::Off;
unsigned g_preparedOpens = 0;
sfc::Mode g_mode = sfc::Mode::Off;
bool g_reserve{};
unsigned g_readErrors{}, g_memoryErrors{};
LogFn g_log = nullptr;
void* g_originalPick = nullptr;
CRITICAL_SECTION g_lock;  // the tables and the counts
std::unique_ptr<sfc::Store> g_store;
std::unique_ptr<sfc::Folders> g_folders;
sfc::Counts g_counts;
unsigned g_mismatchLines = 0;
unsigned __int64 g_fillTicks = 0;
unsigned __int64 g_serveTicks = 0;
unsigned __int64 g_summaryTsc = 0;
LARGE_INTEGER g_summaryQpc{};

LRESULT Game(LPSTR info, UINT message, LPARAM first, LPARAM second) {
	return reinterpret_cast<ProcedureFn>(sfc::kProcedure)(info, message, first, second);
}

MMIOINFO* Record(LPSTR info) {
	return reinterpret_cast<MMIOINFO*>(info);
}

Open* OpenOf(LPSTR info) {
	return reinterpret_cast<Open*>(Record(info)->adwInfo[1]);
}

void Mismatch(const char* what, const char* path, unsigned long long ours, unsigned long long games) {
	EnterCriticalSection(&g_lock);
	++g_counts.mismatches;
	const bool line = g_mismatchLines < kMismatchLines;
	g_mismatchLines += line ? 1u : 0u;
	LeaveCriticalSection(&g_lock);
	if (line) {
		g_log("Route: sound file cache - MISMATCH %s%s%s: kept %llu, the game's file %llu", what, path != nullptr ? " for " : "", path != nullptr ? path : "", ours,
		      games);
	}
}

// MMIOReadBSFileProc 0x006AAAA0 returns 0x105 for a missing handle.
// That is also a valid byte count, so check the handle before reading.
sfc::ReadResult ReadWhole(LPSTR info, sfc::Bytes& bytes) {
	std::unique_ptr<std::uint8_t[]> chunk(new (std::nothrow) std::uint8_t[kChunk]{});
	if (!chunk) return sfc::ReadResult::NoMemory;
	return sfc::ReadContents(bytes, {chunk.get(), kChunk}, g_reserve, [info](std::span<std::uint8_t> dest) -> LRESULT {
		if (!Record(info)->adwInfo[0]) return -1;
		return Game(info, MMIOM_READ, reinterpret_cast<LPARAM>(dest.data()), static_cast<LPARAM>(dest.size()));
	});
}

// Release before fallback even if an unordered_map allocates under the lock.
struct Locked {
	Locked() { EnterCriticalSection(&g_lock); }
	~Locked() { LeaveCriticalSection(&g_lock); }
	Locked(const Locked&) = delete;
	Locked& operator=(const Locked&) = delete;
};

void AllocationFailure() {
	Locked lock;
	++g_memoryErrors;
}

struct OpenPort {
	LPSTR info;
	LPARAM first, second;
	const std::string& key;
	bool prepared;
	unsigned __int64 start;

	UInt32 Open() { return static_cast<UInt32>(Game(info, MMIOM_OPEN, first, second)); }
	void Close() {
		Game(info, MMIOM_CLOSE, 0, 0);
		Record(info)->adwInfo[0] = 0;
	}
	void NoMemory() {
		Locked lock;
		++g_memoryErrors;
		++g_counts.original;
	}
	void OpenFailed(bool hit, UInt32 result) {
		if (hit) {
			Mismatch("an open", reinterpret_cast<const char*>(first), sfc::kAnswerOk, result);
		} else {
			Locked lock;
			++g_counts.notFound;
		}
	}
	void Hit() {
		Locked lock;
		++g_counts.served;
		if (prepared) ++g_preparedOpens;
	}
	sfc::ReadResult Read(sfc::Bytes& bytes) { return ReadWhole(info, bytes); }
	bool Store(const std::shared_ptr<const sfc::Bytes>& bytes, sfc::ReadResult read) {
		Locked lock;
		const bool serve = sfc::KeepRead(*g_store, key, bytes, read);
		if (read == sfc::ReadResult::Invalid || read == sfc::ReadResult::NoMemory) ++g_readErrors;
		else ++(serve ? g_counts.filled : g_counts.tooLarge);
		g_fillTicks += __rdtsc() - start;
		return serve;
	}
	void Publish(std::unique_ptr<sfc::Reader> reader) {
		MMIOINFO* record = Record(info);
		if (!reader->beside) record->adwInfo[0] = 0;
		record->adwInfo[1] = reinterpret_cast<DWORD>(reader.release());
		record->lDiskOffset = 0;
	}
};

LRESULT OnOpen(LPSTR info, LPARAM first, LPARAM second) {
	bird_probe::Timer timer(&bird_probe::Times::open);
	bool prepared = false;
	Record(info)->adwInfo[1] = 0;
	std::string key;
	bool keyOk = false;
	try {
		keyOk = sfc::KeyOf(reinterpret_cast<const char*>(first), &key);
	} catch (const std::bad_alloc&) {
		AllocationFailure();
	}
	std::shared_ptr<const sfc::Bytes> kept;
	sfc::Plan plan;
	{
		Locked lock;
		++g_counts.opens;
		if (keyOk) kept = g_store->Find(key, &prepared);
		plan = sfc::PlanOf(g_mode, keyOk, kept != nullptr, keyOk && !kept && g_store->Refused(key));
		if (plan == sfc::Plan::Original) ++g_counts.original;
	}
	if (plan == sfc::Plan::Original) return Game(info, MMIOM_OPEN, first, second);
	if (bird_probe::current) bird_probe::current->source = kept ? (prepared ? "prepared" : "memory") : "first";
	OpenPort port{info,first,second,key,prepared,kept ? 0 : __rdtsc()};
	const bool compare = g_mode == sfc::Mode::Check || (prepared && g_birds == birds::Mode::Compare);
	return static_cast<LRESULT>(sfc::OpenCached(port, std::move(kept), compare));
}

LRESULT OnRead(LPSTR info, Open* open, LPARAM first, LPARAM second) {
	MMIOINFO* record = Record(info);
	const UInt32 before = static_cast<UInt32>(record->lDiskOffset);
	const UInt32 wanted = static_cast<UInt32>(second);
	if (!open->beside) {
		const sfc::Answer answer = sfc::Read(*open->bytes, &open->cursor, reinterpret_cast<std::uint8_t*>(first), wanted, before);
		record->lDiskOffset = static_cast<LONG>(answer.diskOffset);
		return static_cast<LRESULT>(answer.result);
	}
	const LRESULT games = Game(info, MMIOM_READ, first, second);
	const auto start = open->cursor.position;
	const sfc::Answer answer = sfc::Advance(*open->bytes, &open->cursor, wanted, before);
	const sfc::Answer theirs{static_cast<std::uint32_t>(games), static_cast<std::uint32_t>(record->lDiskOffset)};
	EnterCriticalSection(&g_lock);
	++g_counts.compared;
	LeaveCriticalSection(&g_lock);
	if (!(answer == theirs)) {
		Mismatch("a read's answer", nullptr, answer.result, theirs.result);
	} else if (answer.result != 0 && std::memcmp(open->bytes->data()+start, reinterpret_cast<const void*>(first), answer.result) != 0) {
		Mismatch("a read's bytes at", nullptr, before, before);
	}
	return games;
}

LRESULT OnSeek(LPSTR info, Open* open, LPARAM first, LPARAM second) {
	MMIOINFO* record = Record(info);
	const sfc::Answer answer = sfc::Seek(*open->bytes, &open->cursor, static_cast<std::int32_t>(first), static_cast<std::uint32_t>(second));
	if (!open->beside) {
		record->lDiskOffset = static_cast<LONG>(answer.diskOffset);
		return static_cast<LRESULT>(answer.result);
	}
	const LRESULT games = Game(info, MMIOM_SEEK, first, second);
	const sfc::Answer theirs{static_cast<std::uint32_t>(games), static_cast<std::uint32_t>(record->lDiskOffset)};
	EnterCriticalSection(&g_lock);
	++g_counts.compared;
	LeaveCriticalSection(&g_lock);
	if (!(answer == theirs)) {
		Mismatch("a seek's place", nullptr, answer.diskOffset, theirs.diskOffset);
	}
	return games;
}

LRESULT OnClose(LPSTR info, Open* open) {
	LRESULT result = sfc::kAnswerOk;
	if (open->beside) {
		result = Game(info, MMIOM_CLOSE, 0, 0);
	}
	Record(info)->adwInfo[1] = 0;
	delete open;
	return result;
}

// The procedure mmio calls for a WAV the reader 0x006AABD0 opens, in place of the game's 0x006AAAA0.
LRESULT __stdcall Procedure(LPSTR info, UINT message, LPARAM first, LPARAM second) {
	if (message == MMIOM_OPEN) {
		return OnOpen(info, first, second);
	}
	Open* open = OpenOf(info);
	if (open == nullptr) {
		return Game(info, message, first, second);
	}
	const unsigned __int64 t0 = __rdtsc();
	LRESULT result;
	switch (message) {
		case MMIOM_READ:
			result = OnRead(info, open, first, second);
			break;
		case MMIOM_SEEK:
			result = OnSeek(info, open, first, second);
			break;
		case MMIOM_CLOSE:
			result = OnClose(info, open);
			break;
		default:
			return Game(info, message, first, second);  // a write or an unknown message: logged and refused by the game's
	}
	EnterCriticalSection(&g_lock);
	g_serveTicks += __rdtsc() - t0;
	LeaveCriticalSection(&g_lock);
	return result;
}

// The list belongs to the game even if copying a name fails. 0x006A9D80
// through 0x006A9DDE frees the head alone for an unnamed list.
void ReleaseList(Node* head) {
	if (!head) return;
	const FreeFn release = reinterpret_cast<FreeFn>(kFree);
	const Node* named = head;
	while (named && !named->name) named = named->next;
	if (named) {
		for (Node* node = head; node; node = node->next) release(node->name);
		reinterpret_cast<ListClearFn>(kListClear)(head);
	}
	release(head);
}

std::shared_ptr<const sfc::Names> Listing(const char* pattern, const char* folder) {
	auto names = std::make_shared<sfc::Names>();
	const auto list = reinterpret_cast<ListerFn>(kLister);
	std::unique_ptr<Node,decltype(&ReleaseList)> head(static_cast<Node*>(list(pattern,folder,8,0)), &ReleaseList);
	for (const Node* node = head.get(); node; node = node->next)
		names->push_back(node->name ? sfc::Name{node->name,true} : sfc::Name{std::string(),false});
	return names;
}

// Use the very same archive and loose-file search as playback. No RNG,
// buffer creation or playback at load time. Never hold g_lock across game I/O.
bool ReadBird(const char* path, sfc::Bytes& bytes) {
	MMIOINFO record{};
	auto* info = reinterpret_cast<LPSTR>(&record);
	if (Game(info, MMIOM_OPEN, reinterpret_cast<LPARAM>(path), 0) != sfc::kAnswerOk) return false;
	const bool read = ReadWhole(info, bytes) == sfc::ReadResult::Complete;
	const LRESULT closed = Game(info, MMIOM_CLOSE, 0, 0);
	return read && closed == sfc::kAnswerOk && birds::Complete(bytes);
}

struct BirdPass {
	birds::Budget budget;
	unsigned compared{}, mismatches{};
};

void PrepareBird(const char* path, const char* folder, BirdPass& pass) {
	std::string key;
	if (!sfc::KeyOf(path, &key) || !birds::Candidate(key, folder)) return;
	EnterCriticalSection(&g_lock);
	const bool wanted = g_store->CanPrepare(key);
	LeaveCriticalSection(&g_lock);
	if (!wanted) return;
	auto bytes = std::make_shared<sfc::Bytes>();
	if (!ReadBird(path, *bytes) || !pass.budget.Fits(bytes->size())) return;
	if (g_birds == birds::Mode::Compare) {
		sfc::Bytes fresh;
		++pass.compared;
		if (!ReadBird(path, fresh) || fresh != *bytes) {
			++pass.mismatches;
			return;
		}
	}
	bytes->shrink_to_fit();
	Locked lock;
	if (g_store->Prepare(key, bytes)) pass.budget.Added(bytes->size());
}

std::shared_ptr<const sfc::Names> CachedNames(const char* pattern, const char* path) {
	std::string key;
	if (!sfc::KeyOf(pattern, &key)) return nullptr;
	std::shared_ptr<const sfc::Names> names;
	{
		Locked lock;
		++g_counts.picks;
		names = g_folders->Find(key);
		if (names) ++g_counts.picksKept;
	}
	if (names && g_mode != sfc::Mode::Check) return names;
	const auto listed = Listing(pattern, path);
	const bool differs = names && !sfc::SameNames(*names, *listed);
	{
		Locked lock;
		++g_counts.listings;
		if (differs) ++g_counts.listMismatches;
		if (!names) g_folders->Keep(key, listed);
	}
	if (differs) Mismatch("a folder's listing", pattern, names->size(), listed->size());
	return names ? names : listed;
}

// No RNG consumed before a fallback to 0x006A9CD0.
bool __stdcall Pick(char* path) {
	bird_probe::Timer timer(&bird_probe::Times::pick);
	const auto original = reinterpret_cast<PickFn>(g_originalPick);
	char pattern[sfc::kPathMax + sizeof(kPattern)];
	const std::size_t length = path ? std::strlen(path) : 0;
	if (!*reinterpret_cast<const UInt8*>(kInvalidateOlderFiles) || !length || length + sizeof(kPattern) > sfc::kPathMax)
		return original(path);
	std::memcpy(pattern, path, length);
	std::memcpy(pattern + length, kPattern, sizeof(kPattern));
	std::shared_ptr<const sfc::Names> names;
	try {
		names = CachedNames(pattern,path);
	} catch (const std::bad_alloc&) {
		AllocationFailure();
	}
	if (!names) return original(path);
	if (sfc::CountOf(*names) == 0) {
		return false;
	}
	const int pick = sfc::PickOf(*names, static_cast<std::uint32_t>(reinterpret_cast<RandomFn>(kRandom)(0)));
	if (pick != sfc::kNoPick) {
		const std::string& name = (*names)[static_cast<std::size_t>(pick)].text;
		std::memcpy(path, name.c_str(), name.size() + 1);
	}
	return true;
}

bool PutProcedure(LogFn log) {
	const UInt32 games = sfc::kProcedure;
	if (!Verify(sfc::kProcedureSite, reinterpret_cast<const UInt8*>(&games), sizeof(games))) {
		log("Route: sound file cache - the WAV reader's procedure at %08X is not the game's own; not installed", sfc::kProcedureSite);
		return false;
	}
	const UInt32 ours = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&Procedure));
	if (!SafeWrite(sfc::kProcedureSite, &ours, sizeof(ours))) {
		log("Route: sound file cache - the WAV reader's procedure at %08X could not be written; not installed", sfc::kProcedureSite);
		return false;
	}
	return true;
}

}  // namespace

bool BirdPreloadEnabled() {
	return g_birds != birds::Mode::Off;
}

void PreloadBirdSounds() {
	// Main thread, once per process at the first loader pause.
	static bool attempted = false;
	if (attempted || !BirdPreloadEnabled()) return;
	attempted = true;
	if (*reinterpret_cast<const UInt8*>(kInvalidateOlderFiles) == 0) {
		g_log("BirdPreload: skipped for alternate folder search");
		return;
	}
	LARGE_INTEGER start, end, frequency;
	QueryPerformanceFrequency(&frequency);
	QueryPerformanceCounter(&start);
	BirdPass pass;
	auto& budget = pass.budget;
	try {
		for (const char* folder : birds::kFolders) {
			if (budget.Full()) break;
			const std::string pattern = std::string(folder) + kPattern;
			const auto names = Listing(pattern.c_str(), folder);
			for (const auto& name : *names) {
				if (budget.Full()) break;
				++budget.attempts;
				if (name.named) PrepareBird(name.text.c_str(), folder, pass);
			}
		}
	} catch (const std::bad_alloc&) {
		AllocationFailure();
	}
	QueryPerformanceCounter(&end);
	g_log("BirdPreload: %s attempts %zu kept %zu bytes %zu compared %u mismatches %u load %.3f ms",
	      g_birds == birds::Mode::Compare ? "compare" : "serve", budget.attempts, budget.files, budget.bytes,
	      pass.compared, pass.mismatches, 1000.0 * (end.QuadPart - start.QuadPart) / frequency.QuadPart);
}

void InstallSoundFileCache(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	g_mode = sfc::ModeOf(static_cast<int>(GetPrivateProfileIntA("Route", "SoundFileCache", sfc::Shipped(), iniPath)));
	if (g_mode == sfc::Mode::Off) {
		return;
	}
	g_log = log;
	try {
		g_store = std::make_unique<sfc::Store>();
		g_folders = std::make_unique<sfc::Folders>();
	} catch (const std::bad_alloc&) {
		g_store.reset();
		g_mode = sfc::Mode::Off;
		log("Route: sound cache unavailable, allocation failed");
		return;
	}
	InitializeCriticalSection(&g_lock);
	if (!PutProcedure(log)) {
		g_mode = sfc::Mode::Off;
		return;
	}
	g_reserve = GetPrivateProfileIntA("Route", "SoundReserve", 0, iniPath) == 1;
	g_birds = birds::ModeOf(GetPrivateProfileIntA("Route", "BirdPreload", 0, iniPath), g_mode);
	const bool pick = InstallEntryDetour(kPickName, kPick, kPickBytes, sizeof(kPickBytes), reinterpret_cast<const void*>(&Pick), &g_originalPick, log,
	                                     g_mode == sfc::Mode::Route ? DetourRole::Route : DetourRole::Shadow);
	g_summaryTsc = __rdtsc();
	QueryPerformanceCounter(&g_summaryQpc);
	log("Route: sound file cache%s - a WAV file is read from its file once and from memory after that (files up to %u KiB, %u MiB in all); a sound folder's "
	    "files are %s",
	    g_mode == sfc::Mode::Check ? " (the check: the game's file read beside the kept bytes, every folder listed again)" : "",
	    static_cast<unsigned>(sfc::kFileMax >> 10), static_cast<unsigned>(sfc::kTotalMax >> 20), pick ? "listed once" : "listed every time (the pick's detour was refused)");
}

void LogSoundFileCacheSummary() {
	if (g_mode == sfc::Mode::Off) {
		return;
	}
	EnterCriticalSection(&g_lock);
	const sfc::Counts c = g_counts;
	const unsigned prepared = g_preparedOpens;
	const unsigned __int64 fillTicks = g_fillTicks;
	const unsigned __int64 serveTicks = g_serveTicks;
	const std::size_t files = g_store->Files();
	const std::size_t total = g_store->Total();
	const std::size_t reserved = g_store->Reserved();
	const unsigned errors = g_readErrors, memoryErrors = g_memoryErrors;
	const std::uint64_t dropped = g_store->Dropped();
	const std::size_t folders = g_folders->Size();
	LeaveCriticalSection(&g_lock);
	g_log("SoundReserve: %s, %zu files, %zu bytes, %zu reserved, %u read failures returned to the game",
	      g_reserve ? "on" : "off", files, total, reserved, errors);
	if (memoryErrors) g_log("SoundFileCache: %u allocation failures, optional cache work skipped", memoryErrors);
	if (prepared) g_log("BirdPreload: %u prepared opens since start", prepared);
	const unsigned __int64 tsc = __rdtsc();
	LARGE_INTEGER qpc{};
	LARGE_INTEGER frequency{};
	QueryPerformanceCounter(&qpc);
	QueryPerformanceFrequency(&frequency);
	const double seconds = static_cast<double>(qpc.QuadPart - g_summaryQpc.QuadPart) / static_cast<double>(frequency.QuadPart);
	const double ticksPerMs = seconds > 0.0 ? static_cast<double>(tsc - g_summaryTsc) / (seconds * 1000.0) : 0.0;
	const auto ms = [ticksPerMs](unsigned __int64 ticks) { return ticksPerMs > 0.0 ? static_cast<double>(ticks) / ticksPerMs : 0.0; };
	g_log("Route: sound file cache (%s) - since the start %llu opens: %llu from memory (their reads, seeks and closes %.3f ms in all), %llu read whole and "
	      "kept (%.3f ms in all), %llu left to the game's file (%llu too large, %llu not found); %zu files kept, %.1f MiB, %llu dropped for the budget; folder "
	      "picks %llu, %llu from a kept listing, %llu listings asked, %zu kept; compared %llu, mismatches %llu, listing mismatches %llu",
	      g_mode == sfc::Mode::Route ? "route" : "check", c.opens, c.served, ms(serveTicks), c.filled, ms(fillTicks), c.original + c.tooLarge + c.notFound + errors,
	      c.tooLarge, c.notFound, files, static_cast<double>(total) / (1024.0 * 1024.0), dropped, c.picks, c.picksKept, c.listings, folders, c.compared,
	      c.mismatches, c.listMismatches);
}

}  // namespace obng::plugin
