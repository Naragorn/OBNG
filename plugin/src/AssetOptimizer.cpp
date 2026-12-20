#include "AssetOptimizer.h"

#include <windows.h>
#include <atomic>
#include <cstring>
#include <filesystem>

#include "DdsCache.h"
#include "Memory.h"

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
using namespace mips;
std::atomic<DdsCache*> g_cache{nullptr};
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

HRESULT WINAPI CreateTexture(void* device, const void* input, UINT size, void** output) {
	const auto create = reinterpret_cast<Create>(kThunk);
	auto* cache = g_cache.load(std::memory_order_acquire);
	if (!cache) {
		StartAssetOptimizer();  // Also runs when both loose-list routes are disabled.
		return create(device, input, size, output);
	}
	if (!input || !output || size < kHeader) return create(device, input, size, output);
	const View source(static_cast<const std::uint8_t*>(input), size);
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

}  // namespace

void StartAssetOptimizer() {
	if (!g_enabled.load(std::memory_order_acquire) || g_started.load(std::memory_order_relaxed) || g_started.exchange(true)) return;
	const auto thread = CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
	if (thread) CloseHandle(thread);
	else g_log("AssetOptimizer: worker creation failed (%lu), using originals", GetLastError());
}

void InstallAssetOptimizer(const char* iniPath, LogFn log) {
	if (GetPrivateProfileIntA("Route", "AssetOptimizer", 1, iniPath) != 1 || g_enabled.load()) return;
	if (!LocateTool()) {
		log("AssetOptimizer: no OBNG-texconv.exe beside OBNG.dll, using originals");
		return;
	}
	if (!Verify(kCall, kOriginal, sizeof(kOriginal)) || !Verify(kThunk, kImport, sizeof(kImport))) {
		log("AssetOptimizer: texture call at 007610D3 or its thunk already changed, leaving it alone");
		return;
	}
	g_log = log;
	UInt8 bytes[5] = {0xE8};
	const UInt32 relative = reinterpret_cast<UInt32>(&CreateTexture) - (kCall + 5);
	std::memcpy(bytes + 1, &relative, sizeof(relative));
	if (!SafeWrite(kCall, bytes, sizeof(bytes))) {
		log("AssetOptimizer: could not install texture call, using originals");
		return;
	}
	g_enabled.store(true, std::memory_order_release);
	log("AssetOptimizer: DDS mipmaps on at 007610D3, originals read only, cache under LocalAppData/OBNG/DDS-v1");
}

void LogAssetOptimizerSummary() {
	if (!g_enabled.load()) return;
	const auto hits = g_hits.exchange(0), retry = g_retry.exchange(0), errors = g_errors.exchange(0);
	if (hits || retry || errors) g_log("AssetOptimizer: %u cached uploads, %u D3DX retries, %u preparation errors", hits, retry, errors);
}

}  // namespace obng::plugin
