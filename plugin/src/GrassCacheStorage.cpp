#include "GrassCacheStorage.h"

#include <windows.h>
#include <atomic>
#include <cstring>
#include <memory>
#include <new>
#include <string>

#include "LodLists.h"
#include "engine/render/GrassPlacementFile.h"

namespace obng::plugin::grass_storage {
namespace {
namespace gc = engine::render::grass_cache;
constexpr DWORD kLimit = sizeof(gc::Header) + sizeof(gc::Patch) * Table::capacity;

struct Store {
	Table& table;
	LogFn log;
	UInt64 profile;
	std::string folder, path;
};
std::atomic<bool> g_dirty{false};
bool g_writing = false;

bool Load(Store& store) {
	const HANDLE file = CreateFileA(store.path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
	                                nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
	if (file == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;
	LARGE_INTEGER size{};
	const bool bounded = GetFileSizeEx(file, &size) && size.QuadPart >= sizeof(UInt32) && size.QuadPart <= kLimit;
	std::unique_ptr<gc::Byte[]> data(bounded ? new (std::nothrow) gc::Byte[size.LowPart] : nullptr);
	DWORD got = 0;
	const bool ok = data && ReadFile(file, data.get(), size.LowPart, &got, nullptr) && got == size.LowPart;
	CloseHandle(file);
	// A file at this name that isn't ours must never be replaced.
	UInt32 magic = 0;
	if (ok) std::memcpy(&magic, data.get(), sizeof(magic));
	if (magic != gc::kMagic) return false;
	const UInt32 loaded = gc::Restore({data.get(), got}, store.profile, store.table);
	if (loaded) store.log("GrassCache: preloaded %u placements from %u bytes", loaded, got);
	else store.log("GrassCache: profile changed or snapshot invalid, starting empty");
	return true;
}

bool Publish(const Store& store, gc::View bytes) {
	char temporary[MAX_PATH]{};
	if (bytes.empty() || !GetTempFileNameA(store.folder.c_str(), "OGC", 0, temporary)) return false;
	const HANDLE file = CreateFileA(temporary, GENERIC_WRITE, 0, nullptr, TRUNCATE_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	bool ok = false;
	if (file != INVALID_HANDLE_VALUE) {
		DWORD wrote = 0;
		ok = WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &wrote, nullptr) && wrote == bytes.size();
		ok = CloseHandle(file) && ok;
	}
	if (ok && MoveFileExA(temporary, store.path.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
	DeleteFileA(temporary);
	return false;
}

// The same lifetime as the other plugin workers. The hot path only marks a change.
DWORD WINAPI Worker(void* context) {
	auto& store = *static_cast<Store*>(context);
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
	for (;;) {
		Sleep(10000);
		if (!g_dirty.exchange(false, std::memory_order_acquire)) continue;
		std::unique_ptr<gc::Byte[]> data(new (std::nothrow) gc::Byte[kLimit]);
		if (!data) {
			store.log("GrassCache: snapshot skipped, no buffer");
			continue;
		}
		gc::Writer writer({data.get(), kLimit});
		if (!store.table.Snapshot([&](const gc::Patch& patch) { return writer.Add(patch); })) {
			g_dirty.store(true, std::memory_order_release);
			continue;
		}
		const auto bytes = writer.Finish(store.profile);
		if (!Publish(store, bytes)) store.log("GrassCache: could not publish the snapshot");
	}
}
}  // namespace

void Start(Table& table, const char* iniPath, LogFn log) {
	const auto disk = GetPrivateProfileIntA("Route", "GrassCacheDisk", 1, iniPath);
	if (disk != 1 && disk != 2) return;
	UInt64 profile = 0;
	const char* slash = std::strrchr(iniPath, '\\');
	if (!slash || !ActivePluginFingerprint(profile)) {
		log("GrassCache: RAM only, no plugin fingerprint");
		return;
	}
	// Mode 2 is the preparer's private --data-from directory in a harness mirror.
	const std::string folder = disk == 2 ? "Data\\OBNGGrassOutput\\" : std::string(iniPath, slash + 1);
	auto state = std::make_unique<Store>(Store{table, log, profile, folder, folder + "OBNG-Grass.bin"});
	if (!Load(*state)) {
		log("GrassCache: RAM only, unreadable or foreign snapshot");
		return;
	}
	HANDLE worker = CreateThread(nullptr, 0, &Worker, state.get(), 0, nullptr);
	if (!worker) {
		log("GrassCache: RAM only, no snapshot worker");
		return;
	}
	state.release();
	CloseHandle(worker);
	g_writing = true;
}

void Changed() {
	if (g_writing) g_dirty.store(true, std::memory_order_release);
}
}  // namespace obng::plugin::grass_storage
