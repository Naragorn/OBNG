#include "BirdSoundProbe.h"

#include <windows.h>
#include <cstring>

#include "Memory.h"
#include "SlowCallProbe.h"
#include "engine/sound/BirdPreloadLogic.h"

namespace obng::plugin::bird_probe {
namespace {

struct Record {
	Times times;
	Ticks total;
	LONGLONG end;
	unsigned folder;
};

constexpr unsigned kCapacity = 128;
Record g_records[kCapacity];
SRWLOCK g_lock = SRWLOCK_INIT;
unsigned g_count{}, g_dropped{};
bool g_on = false;

using CreateFn = HRESULT(__stdcall*)(void*, const void*, void**, void*);
HRESULT __stdcall TimedCreate(void* self, const void* desc, void** buffer, void* outer) {
	const auto create = reinterpret_cast<CreateFn>((*reinterpret_cast<void***>(self))[3]);
	Timer timer(&Times::create);
	return create(self, desc, buffer, outer);
}

}  // namespace

void Install(LogFn log) {
	// Read in 1.2.416 and AudioManager.cpp, CreateSoundBuffer in the WAV reader.
	// All four stdcall arguments are already on the stack at the vtable load.
	constexpr UInt32 site = 0x006AAF23;
	constexpr UInt8 expected[] = {0x8B, 0x41, 0x0C, 0xFF, 0xD0};
	UInt8 patch[5] = {0xE8};
	const UInt32 rel = reinterpret_cast<UInt32>(&TimedCreate) - (site + 5);
	std::memcpy(patch + 1, &rel, sizeof(rel));
	g_on = Verify(site, expected, sizeof(expected)) && SafeWrite(site, patch, sizeof(patch));
	log("BirdSound: WAV buffer probe at %08X %s", site, g_on ? "installed" : "refused");
}

unsigned Folder(const char* path) {
	if (!g_on || !path) return 0;
	unsigned id = 0;
	for (const char* folder : engine::sound::birds::kFolders) {
		++id;
		if (!_stricmp(folder, path)) return id;
	}
	return 0;
}

void Note(unsigned folder, const Times& times, Ticks total) {
	LARGE_INTEGER end;
	QueryPerformanceCounter(&end);
	AcquireSRWLockExclusive(&g_lock);
	if (g_count < kCapacity) g_records[g_count++] = {times, total, end.QuadPart, folder};
	else ++g_dropped;
	ReleaseSRWLockExclusive(&g_lock);
}

void Summary(LogFn log, double ticksPerMs) {
	if (!g_on) return;
	Record copy[kCapacity];
	AcquireSRWLockExclusive(&g_lock);
	const unsigned count = g_count, dropped = g_dropped;
	std::memcpy(copy, g_records, count * sizeof(Record));
	g_count = g_dropped = 0;
	ReleaseSRWLockExclusive(&g_lock);
	if (dropped) log("BirdSound: dropped %u", dropped);
	for (unsigned i = 0; i < count; ++i) {
		const auto& r = copy[i];
		const auto& t = r.times;
		log("BirdSound: end %lld folder %s source %s total %.4f pick %.4f open %.4f create %.4f copy %.4f ms",
		    r.end, r.folder == 1 ? "forest" : "generic", t.source, r.total / ticksPerMs, t.pick / ticksPerMs,
		    t.open / ticksPerMs, t.create / ticksPerMs, t.copy / ticksPerMs);
	}
}

}  // namespace obng::plugin::bird_probe
