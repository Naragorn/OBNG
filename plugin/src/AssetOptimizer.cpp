#include "AssetOptimizer.h"
#include "BetterCitiesShapes.h"
#include "MeshMerge.h"

#include <windows.h>
#include <atomic>
#include <cstring>
#include <filesystem>

#include "DdsCache.h"
#include "Memory.h"
#include "PackedTextures.h"
#include "engine/io/TextureRoute.h"

namespace obng::plugin {
namespace {

// Oblivion.exe 1.2.0416, 0x007610CF pushes the four WINAPI arguments.
// E8 F0 09 24 00 calls 0x009A1AC8, FF 25 64 83 A2 00 goes to the PE import
// D3DXCreateTextureFromFileInMemory. Independent sites in Proto's
// ResampleCache.cpp and NiDX9SourceTextureData's reconstructed 2D branch.
constexpr UInt32 kCall = 0x007610D3, kThunk = 0x009A1AC8;
constexpr UInt8 kOriginal[] = {0xE8, 0xF0, 0x09, 0x24, 0x00};
constexpr UInt8 kImport[] = {0xFF, 0x25, 0x64, 0x83, 0xA2, 0x00};
using Create = HRESULT(WINAPI*)(void*, const void*, UINT, void**);
namespace tx = obng::engine::textures;
Create g_create = nullptr;
using namespace mips;
std::atomic<DdsCache*> g_cache{nullptr};
std::atomic<PackedTextures*> g_packed{nullptr};
std::atomic<unsigned> g_packedHits{0}, g_packedRefused{0};
std::atomic<long long> g_saved{0};
bool g_compress = false;
std::atomic<bool> g_started{false}, g_enabled{false};
std::atomic<unsigned> g_hits{0}, g_retry{0}, g_errors{0};
LogFn g_log = nullptr;
wchar_t g_tool[MAX_PATH]{};

DWORD WINAPI Worker(void*) {
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
	try {
		wchar_t local[MAX_PATH]{}, game[MAX_PATH]{};
		const auto root = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
		const auto exe = GetModuleFileNameW(nullptr, game, MAX_PATH);
		if (!root || root >= MAX_PATH || !exe || exe >= MAX_PATH || !Path(local).is_absolute()) {
			g_log("AssetOptimizer: no private cache path, using originals");
			return 0;
		}
		// The engine and the worker share this object until process exit.
		auto* cache = new DdsCache(Path(local) / "OBNG" / "DDS-v1", g_tool, g_log);
		g_cache.store(cache, std::memory_order_release);
		cache->Scan(Path(game).parent_path() / "Data" / "Textures");
		cache->ProcessRequests();
	} catch (...) {
		g_cache.store(nullptr, std::memory_order_release);
		g_log("AssetOptimizer: worker stopped, using originals");
	}
	return 0;
}

DWORD WINAPI PackedWorker(void*) {
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
	try {
		wchar_t local[MAX_PATH]{};
		const auto root = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
		if (!root || root >= MAX_PATH || !Path(local).is_absolute()) return 0;
		auto* packed = new PackedTextures(Path(local) / "OBNG" / "DXT-v1", g_tool, g_log);
		g_packed.store(packed, std::memory_order_release);
		packed->Work();
	} catch (...) {
		g_packed.store(nullptr, std::memory_order_release);
		g_log("CompressTextures: worker stopped, using originals");
	}
	return 0;
}

// True: made from the compressed copy.
bool CreatePacked(void* device, View source, void** output) {
	auto* const packed = g_packed.load(std::memory_order_acquire);
	if (!packed) return false;
	try {
		const auto copy = packed->Prepared(source);
		if (copy.empty()) return false;
		void* texture = nullptr;
		if (FAILED(g_create(device, copy.data(), static_cast<UINT>(copy.size()), &texture)) || !texture) {
			packed->Refuse(source);
			g_packedRefused.fetch_add(1, std::memory_order_relaxed);
			return false;
		}
		*output = texture;
		g_packedHits.fetch_add(1, std::memory_order_relaxed);
		g_saved.fetch_add(static_cast<long long>(source.size()) - static_cast<long long>(copy.size()), std::memory_order_relaxed);
		return true;
	} catch (...) {
		g_errors.fetch_add(1, std::memory_order_relaxed);
		return false;
	}
}

HRESULT WINAPI CreateTexture(void* device, const void* input, UINT size, void** output) {
	const auto create = g_create;
	auto* cache = g_cache.load(std::memory_order_acquire);
	if (!cache) {
		StartAssetOptimizer();  // Also runs when both loose-list routes are disabled.
		return create(device, input, size, output);
	}
	if (!input || !output || size < kHeader) return create(device, input, size, output);
	const View source(static_cast<const std::uint8_t*>(input), size);
	if (CreatePacked(device, source, output)) return S_OK;
	Bytes prepared;
	try {
		prepared = cache->Prepared(source);
	} catch (...) {
		g_errors.fetch_add(1, std::memory_order_relaxed);
	}
	return Upload(source, prepared, [&](View data) -> HRESULT {
		if (data.data() == source.data()) return create(device, input, size, output);
		void* texture = nullptr;
		const HRESULT result = create(device, data.data(), static_cast<UINT>(data.size()), &texture);
		if (FAILED(result) || !texture) {
			g_retry.fetch_add(1, std::memory_order_relaxed);
			return E_FAIL;
		}
		*output = texture;
		g_hits.fetch_add(1, std::memory_order_relaxed);
		return result;
	});
}

bool LocateTool() {
	HMODULE module = nullptr;
	if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
	                        reinterpret_cast<LPCWSTR>(&g_tool), &module)) return false;
	const auto length = GetModuleFileNameW(module, g_tool, MAX_PATH);
	if (!length || length >= MAX_PATH) return false;
	auto* slash = std::wcsrchr(g_tool, L'\\');
	constexpr wchar_t name[] = L"OBNG-texconv.exe";
	if (!slash || (slash - g_tool) + 1 + std::size(name) > MAX_PATH) return false;
	std::memcpy(slash + 1, name, sizeof(name));
	const auto attrs = GetFileAttributesW(g_tool);
	return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
}

// The version is set only for Known.
tx::Peer FindCompanion(HMODULE loaded, const char*& version) {
	wchar_t path[MAX_PATH]{};
	try {
		if (loaded) {
			const auto len = GetModuleFileNameW(loaded, path, MAX_PATH);
			if (!len || len >= MAX_PATH) return tx::Peer::Unknown;
		}
		const Path file = loaded ? Path(path) : Path(g_tool).parent_path() / "ProtoEngineRefinements.dll";
		if (!loaded && GetFileAttributesW(file.c_str()) == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_FILE_NOT_FOUND)
			return tx::Peer::Absent;
		for (const auto& build : tx::kCompanions) {
			if (!MatchesFile(file, build.length, build.sha256)) continue;
			version = build.version;
			return tx::Peer::Known;
		}
		return tx::Peer::Unknown;
	} catch (...) {
		return tx::Peer::Unknown;
	}
}

tx::Owner CallOwner(HMODULE module) {
	if (Verify(kCall, kOriginal, sizeof(kOriginal))) return tx::Owner::Game;
	if (!module || *reinterpret_cast<const UInt8*>(kCall) != 0xe8) return tx::Owner::Other;
	UInt32 relative;
	std::memcpy(&relative, reinterpret_cast<const void*>(kCall + 1), 4);
	const auto target = reinterpret_cast<const void*>(kCall + 5 + relative);
	MEMORY_BASIC_INFORMATION info{};
	return VirtualQuery(target, &info, sizeof(info)) && info.AllocationBase == module ? tx::Owner::Peer : tx::Owner::Other;
}

// PE import RVA 0x00628364, independently the operand of the sole thunk
// at 0x009A1AC8. ResampleCache.cpp forwards to that thunk. Keep the engine
// call unchanged so the outer handler can also install after OBNG.
bool InstallTextureRoute(LogFn log) {
	auto* slot = reinterpret_cast<void* volatile*>(0x00A28364);
	auto module = GetModuleHandleW(L"d3dx9_27.dll");
	auto original = module ? GetProcAddress(module, "D3DXCreateTextureFromFileInMemory") : nullptr;
	auto peer = GetModuleHandleW(L"ProtoEngineRefinements.dll");
	const char* version = "";
	const auto policy = tx::Select(CallOwner(peer), FindCompanion(peer, version), Verify(kThunk, kImport, sizeof(kImport)),
	                               original && *slot == reinterpret_cast<void*>(original));
	if (policy == tx::Route::Skip) {
		log("AssetOptimizer: unknown companion or occupied texture call, thunk or import. Left unchanged");
		return false;
	}
	if (policy == tx::Route::Direct) {
		g_create = reinterpret_cast<Create>(kThunk);
		UInt8 bytes[5] = {0xE8};
		const UInt32 relative = reinterpret_cast<UInt32>(&CreateTexture) - (kCall + 5);
		std::memcpy(bytes + 1, &relative, sizeof(relative));
		return SafeWrite(kCall, bytes, sizeof(bytes));
	}
	g_create = reinterpret_cast<Create>(original);
	DWORD old = 0, ignored = 0;
	if (!VirtualProtect(const_cast<void**>(slot), sizeof(*slot), PAGE_READWRITE, &old)) return false;
	auto previous = InterlockedCompareExchangePointer(slot, reinterpret_cast<void*>(&CreateTexture), reinterpret_cast<void*>(original));
	if (!VirtualProtect(const_cast<void**>(slot), sizeof(*slot), old, &ignored))
		log("AssetOptimizer: failed to restore import page protection (%lu)", GetLastError());
	if (previous != reinterpret_cast<void*>(original)) return false;
	log("AssetOptimizer: Engine Refinements %s detected. Shared D3DX import 00A28364, leaving 007610D3 to ResampleCache", version);
	return true;
}

}  // namespace

void StartAssetOptimizer() {
	if (!g_enabled.load(std::memory_order_acquire) || g_started.load(std::memory_order_relaxed) || g_started.exchange(true)) return;
	const auto thread = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
	if (g_compress)
		if (const auto second = CreateThread(nullptr, 0, PackedWorker, nullptr, 0, nullptr)) CloseHandle(second);
	if (thread) CloseHandle(thread);
	else g_log("AssetOptimizer: worker creation failed (%lu), using originals", GetLastError());
}

void InstallAssetOptimizer(const char* iniPath, LogFn log) {
	// Both use the one load call. The general merge covers what the Better Cities list does.
	InstallMeshMerge(iniPath, log);
	InstallBetterCitiesShapes(iniPath, log);
	if (GetPrivateProfileIntA("Route", "AssetOptimizer", 1, iniPath) != 1 || g_enabled.load()) return;
	if (!LocateTool()) {
		log("AssetOptimizer: no OBNG-texconv.exe beside OBNG.dll, using originals");
		return;
	}
	g_log = log;
	g_compress = GetPrivateProfileIntA("Route", "CompressTextures", 0, iniPath) == 1;
	if (!InstallTextureRoute(log)) {
		log("AssetOptimizer: texture route unavailable, using originals");
		return;
	}
	g_enabled.store(true, std::memory_order_release);
	log("AssetOptimizer: DDS mipmaps on, originals read only, cache under LocalAppData/OBNG/DDS-v1");
}

void LogAssetOptimizerSummary() {
	LogMeshMerge();
	LogBetterCitiesShapes();
	if (!g_enabled.load()) return;
	if (const auto used = g_packedHits.load(), refused = g_packedRefused.load(); used || refused)
		g_log("CompressTextures: %u textures from their copies, %.1f MB less, %u turned down by Direct3D", used, static_cast<double>(g_saved.load()) / 1e6, refused);
	const auto hits = g_hits.exchange(0), retry = g_retry.exchange(0), errors = g_errors.exchange(0);
	if (hits || retry || errors) g_log("AssetOptimizer: %u cached uploads, %u D3DX retries, %u preparation errors", hits, retry, errors);
}

}  // namespace obng::plugin
