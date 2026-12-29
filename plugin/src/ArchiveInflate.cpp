#include "ArchiveInflate.h"

#include <windows.h>
#include <atomic>
#include <cstring>
#include <memory>
#include <new>

#include "ArchiveInflateLogic.h"
#include "NativeCachePatch.h"
#include "StepHooks.h"

namespace obng::plugin {
namespace {
using namespace archive;
namespace inflate = engine::inflate;

// 1.2.0416, zlib 1.2.1's inflate(z_stream*, int flush), __cdecl, and its two calls: in the packed
// archive file's read 0x0042C6F0 and in TESFile's 0x00450550.
constexpr UInt32 kInflate = 0x007425A0, kArchiveCall = 0x0042C798, kRecordCall = 0x0045068B;
constexpr UInt8 kInflateStart[] = {0x8b, 0x44, 0x24, 0x04, 0x83, 0xec, 0x2c, 0x85, 0xc0, 0x57};
// The size of the archive files' buffers: 2 MB, and 128 KB once 0x0042BA50 has run at the end of the start-up.
constexpr UInt32 kRoom = 0x00B04360;
// CompressedArchiveFile::ReadF(void* to, bytes); to may be null, which skips.
constexpr UInt32 kRead = 0x0042C6F0;
constexpr UInt8 kReadStart[] = {0x53, 0x55, 0x8b, 0x6c, 0x24, 0x10};
// ArchiveFile::ReadFromArchive(void* to, bytes, offset from the file's place), under the archive's lock.
constexpr UInt32 kFromArchive = 0x0042C3E0;
constexpr UInt8 kFromArchiveStart[] = {0x53, 0x8b, 0x5c, 0x24, 0x10, 0x56, 0x8b, 0xf1};
constexpr UInt32 kNew = 0x00401F00, kDelete = 0x00401F20;  // __cdecl, the game's heap
constexpr UInt32 kInit = 0x00742490, kEnd = 0x00743970;    // inflateInit_, inflateEnd
using Read = UInt32(__thiscall*)(PackedFile*, void*, UInt32);
using FromArchive = UInt32(__thiscall*)(PackedFile*, void*, UInt32, SInt32);
using Inflate = int(__cdecl*)(Stream*, int);

LogFn g_log = nullptr;
int g_mode = 0;
void* g_read = nullptr;
std::atomic<DWORD> g_mainThread{};  // the update step's, known from the first step on

struct Counts {
	std::atomic<unsigned> whole{}, refused{}, parts{}, different{};
	std::atomic<long long> bytes{}, ours{}, games{};
	std::atomic<long long> mainTicks{}, mainLongest{};
	std::atomic<unsigned> main{};
};
Counts g_counts[3];  // archives, records, the archives' big files

long long Now() {
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	return now.QuadPart;
}

void OnMain(Counts& c, long long took) {
	if (GetCurrentThreadId() != g_mainThread.load(std::memory_order_relaxed)) return;
	++c.main;
	c.mainTicks += took;
	for (auto seen = c.mainLongest.load(); took > seen && !c.mainLongest.compare_exchange_weak(seen, took);) {}
}

bool Unpack(const Stream& s, UInt8* out, std::size_t& used) {
	inflate::Tables tables;
	return inflate::Unpack({reinterpret_cast<const UInt8*>(s.nextIn), s.availIn}, {out, s.availOut}, tables, used);
}

// Ours into memory of its own, then the game's as always.
int Compare(Stream* s, int flush, Counts& c) {
	const auto original = reinterpret_cast<Inflate>(kInflate);
	const auto size = s->availOut;
	auto* const out = reinterpret_cast<const UInt8*>(s->nextOut);
	const std::unique_ptr<UInt8[]> mine(new (std::nothrow) UInt8[size]);
	if (!mine) return original(s, flush);
	std::size_t used = 0;
	const auto start = Now();
	const bool good = Unpack(*s, mine.get(), used);
	const auto between = Now();
	const auto result = original(s, flush);
	const auto end = Now();
	c.ours += between - start;
	c.games += end - between;
	c.bytes += size;
	++(good ? c.whole : c.refused);
	OnMain(c, end - between);
	const bool same = result == kStreamEnd && s->totalOut == size && s->totalIn == used && !std::memcmp(mine.get(), out, size);
	if (good && !same && c.different++ < 8) g_log("ArchiveInflate: DIFFERENT, %u bytes, the game's zlib said %d", size, result);
	return result;
}

template <int kind>
int __cdecl Hook(Stream* s, int flush) {
	auto& c = g_counts[kind];
	const auto original = reinterpret_cast<Inflate>(kInflate);
	if (!s) return original(s, flush);
	const auto way = WayOf(*s, kind == 0 ? *reinterpret_cast<const UInt32*>(kRoom) : 0);
	if (way == Way::Done) return kStreamEnd;
	const auto start = Now();
	if (way == Way::Whole) {
		if (g_mode == 1) return Compare(s, flush, c);
		std::size_t used = 0;
		auto* const out = reinterpret_cast<UInt8*>(s->nextOut);
		if (Unpack(*s, out, used)) {
			const auto* const sum = reinterpret_cast<const UInt8*>(s->nextIn) + used - 4;
			c.bytes += s->availOut;
			Finish(*s, used, static_cast<UInt32>(sum[0]) << 24 | sum[1] << 16 | sum[2] << 8 | sum[3]);
			const auto took = Now() - start;
			c.ours += took;
			++c.whole;
			OnMain(c, took);
			return kStreamEnd;
		}
		++c.refused;
	} else {
		++c.parts;
	}
	const auto result = original(s, flush);
	const auto took = Now() - start;
	c.games += took;
	OnMain(c, took);
	return result;
}

// All of the file's packed bytes behind the size word: what its buffer has, the rest from the archive.
std::unique_ptr<UInt8[]> Gather(PackedFile* f) {
	const auto size = f->packedSize - 4, has = f->inHas - 4;
	std::unique_ptr<UInt8[]> all(new (std::nothrow) UInt8[size]);
	if (!all) return all;
	std::memcpy(all.get(), reinterpret_cast<const UInt8*>(f->in) + 4, has);
	const auto rest = size - has;
	if (rest && reinterpret_cast<FromArchive>(kFromArchive)(f, all.get() + has, rest, static_cast<SInt32>(has)) != rest) all.reset();
	return all;
}

// The game's zlib over the same bytes, in a stream of its own.
void CompareBig(const PackedFile& f, const Stream& like, const UInt8* packed) {
	auto& c = g_counts[2];
	Stream s = like;
	const std::unique_ptr<UInt8[]> out(new (std::nothrow) UInt8[f.size]);
	if (!out) return;
	s.nextIn = reinterpret_cast<UInt32>(packed), s.availIn = f.packedSize - 4;
	s.nextOut = reinterpret_cast<UInt32>(out.get()), s.availOut = f.size;
	if (reinterpret_cast<int(__cdecl*)(Stream*, const char*, int)>(kInit)(&s, "1.2.1", sizeof(Stream))) return;
	Compare(&s, 2, c);
	reinterpret_cast<int(__cdecl*)(Stream*)>(kEnd)(&s);
}

// Leaves the file as it was when it says false.
bool ReadBig(PackedFile* f, Stream* s, void* to, Big big) {
	auto& c = g_counts[2];
	const auto start = Now();
	const auto packed = Gather(f);
	if (!packed) return ++c.refused, false;
	if (g_mode == 1) return CompareBig(*f, *s, packed.get()), false;
	auto* const out = big == Big::Direct ? static_cast<UInt8*>(to) : static_cast<UInt8*>(reinterpret_cast<void*(__cdecl*)(UInt32)>(kNew)(f->size));
	if (!out) return ++c.refused, false;
	Stream whole = *s;
	whole.nextIn = reinterpret_cast<UInt32>(packed.get()), whole.availIn = f->packedSize - 4;
	whole.availOut = f->size;
	std::size_t used = 0;
	const bool good = Unpack(whole, out, used);
	const auto took = Now() - start;
	c.ours += took;
	OnMain(c, took);
	++(good ? c.whole : c.refused);
	if (big == Big::Kept) {
		const auto drop = reinterpret_cast<void(__cdecl*)(void*)>(kDelete);
		if (!good) return drop(out), false;
		drop(reinterpret_cast<void*>(f->out));
		f->out = reinterpret_cast<UInt32>(out);
		f->outRoom = f->outHas = f->size;
	}
	if (!good) return false;
	c.bytes += f->size;
	// A later read finds the stream at its end (WayOf), whatever the buffers hold.
	s->totalIn = static_cast<UInt32>(used), s->totalOut = f->size, s->reserved = kMark;
	return true;
}

UInt32 __fastcall ReadHook(PackedFile* f, void*, void* to, UInt32 bytes) {
	const auto original = reinterpret_cast<Read>(g_read);
	auto* const s = reinterpret_cast<Stream*>(f->stream);
	const auto big = s ? BigOf(*f, *s, reinterpret_cast<UInt32>(to), bytes) : Big::No;
	if (big == Big::No || !ReadBig(f, s, to, big)) return original(f, to, bytes);
	return big == Big::Direct ? f->size : original(f, to, bytes);
}

void BeforeStep() {
	g_mainThread.store(GetCurrentThreadId(), std::memory_order_relaxed);
}
}  // namespace

void InstallArchiveInflate(const char* iniPath, LogFn log) {
	const auto mode = GetPrivateProfileIntA("Route", "ArchiveInflate", 0, iniPath);
	if ((mode != 1 && mode != 2) || g_mode) return;
	g_log = log;
	const native::Call calls[] = {{kArchiveCall, kInflate, reinterpret_cast<const void*>(&Hook<0>)},
	                              {kRecordCall, kInflate, reinterpret_cast<const void*>(&Hook<1>)}};
	// Another plugin may have put a zlib of its own there; then it stays with that one.
	if (!Verify(kInflate, kInflateStart, sizeof(kInflateStart))) {
		log("ArchiveInflate: another plugin's zlib or unknown code, left alone");
		return;
	}
	g_mode = static_cast<int>(mode);
	if (!native::InstallCalls(calls)) {
		g_mode = 0;
		log("ArchiveInflate: unknown code at the calls, left alone");
		return;
	}
	if (!Verify(kFromArchive, kFromArchiveStart, sizeof(kFromArchiveStart)) ||
	    !InstallEntryDetour("CompressedArchiveFile::ReadF 0x0042C6F0 (archive inflate)", kRead, kReadStart, sizeof(kReadStart), reinterpret_cast<const void*>(&ReadHook), &g_read, log, DetourRole::Route))
		log("ArchiveInflate: big files stay with the game's zlib");
	AddStepHook(&BeforeStep, "the archive inflate's main thread", log);
	log("ArchiveInflate: %s", mode == 1 ? "comparing with the game's zlib" : "on");
}

void LogArchiveInflate() {
	if (!g_mode) return;
	LARGE_INTEGER rate;
	QueryPerformanceFrequency(&rate);
	const auto ms = [&](long long ticks) { return 1000.0 * static_cast<double>(ticks) / static_cast<double>(rate.QuadPart); };
	constexpr const char* names[] = {"archives", "records", "big files"};
	for (int kind = 0; kind < 3; ++kind) {
		const auto& c = g_counts[kind];
		if (!c.whole && !c.refused && !c.parts) continue;
		g_log("ArchiveInflate: %s: %u whole (%.1f MB), %u refused, %u in parts, %u different; ours %.1f ms, the game's %.1f ms; on the main thread %u, %.1f ms, longest %.2f ms",
		      names[kind], c.whole.load(), static_cast<double>(c.bytes.load()) / 1e6, c.refused.load(), c.parts.load(), c.different.load(), ms(c.ours.load()),
		      ms(c.games.load()), c.main.load(), ms(c.mainTicks.load()), ms(c.mainLongest.load()));
	}
}

}  // namespace obng::plugin
