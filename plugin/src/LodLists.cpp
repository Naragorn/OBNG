#include "LodLists.h"

#include <windows.h>

#include <shlobj.h>

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <unordered_set>
#include <vector>

#include "LodListLogic.h"
#include "Memory.h"

namespace obng::plugin {

namespace {

namespace ll = lod_lists;

// Read in the shipped bytes (disassembled) and in the reconstructed source, which agree:
// - DistantLODLoader::QueueCellLoad 0x004BD430 asks FileFinder::Exist for the cell's file (0x004BD59B: load the
//   vtable, its slot +4, four arguments, the call through edx; esi holds the DISTANT_LOD_DATA: x +0x00, y +0x04,
//   world +0x08) and makes the loader's task only when the answer is not 0. The file's name comes from a sprintf whose
//   format string is pushed at 0x004BD57F.
// - TESWorldSpace::LoadDistant3DForCell 0x004F1990, __thiscall(x, y, map, what, file), RET 0x14, runs on the IO
//   thread and hands the file to the reader.
// - The reader, TESObjectCELL::LoadDistant3DFromExternalFile 0x004D16D0, cdecl(file, map, what), uses of the file
//   object only: vtable +0x18 Open(0, 0), the byte "good" at +0x24, the function pointer at +0x04
//   cdecl(file, buffer, bytes, sizes, count) -> bytes read, vtable +0x0C Seek(offset, from), and vtable +0x00 the
//   deleting destructor (1) at its end.
// - TESWorldSpace::GetCellHasLODObjects 0x004F0DA0, __thiscall(short x, short y), RET 8.
// - TESForm's form id at +0x0C.
constexpr UInt32 kNamePush = 0x004BD57F;
constexpr UInt8 kNamePushBytes[] = {0x68, 0x58, 0x5B, 0xA4, 0x00};  // push 0x00A45B58 "DistantLOD\\%s_%i_%i.lod"
constexpr UInt32 kExistSite = 0x004BD59B;
constexpr UInt8 kExistBytes[] = {0x8B, 0x11, 0x8B, 0x52, 0x04, 0x6A, 0x01, 0x57, 0x57, 0x8D, 0x44, 0x24, 0x30, 0x50, 0xFF, 0xD2};
constexpr UInt32 kLoadCell = 0x004F1990;
constexpr UInt8 kLoadCellBytes[] = {0x51, 0x83, 0x7C, 0x24, 0x10, 0x00};  // push ecx; cmp dword ptr [esp+10h],0
constexpr UInt32 kHasObjects = 0x004F0DA0;
constexpr UInt8 kHasObjectsBytes[] = {0x80, 0xB9, 0xD8, 0x00, 0x00, 0x00, 0x00};  // cmp byte ptr [ecx+0D8h],0
constexpr UInt32 kReader = 0x004D16D0;
constexpr UInt8 kReaderBytes[] = {0x6A, 0xFF, 0x68, 0x2B, 0x55, 0x9B, 0x00};  // push -1; push 0x009B552B
constexpr UInt32 kFormId = 0x0C;

LogFn g_log = nullptr;
// Read by the game for the process's life: a name no file has, so the task's own look for the file ends at once.
char g_nameFormat[] = "OBNG\\none\\%s_%i_%i.lod";
// The lists, built once before the hooks go in and only read after (the main thread and the IO thread).
std::map<ll::CellKey, std::vector<UInt8>> g_cells;
std::unordered_set<UInt32> g_worlds;  // worldspaces that have lists of their own
void* g_loadCellOriginal = nullptr;
void* g_hasObjectsOriginal = nullptr;
volatile LONG g_served = 0;

double Ms(const LARGE_INTEGER& from) {
	LARGE_INTEGER now, frequency;
	QueryPerformanceCounter(&now);
	QueryPerformanceFrequency(&frequency);
	return static_cast<double>(now.QuadPart - from.QuadPart) * 1000.0 / static_cast<double>(frequency.QuadPart);
}

bool ReadWhole(const std::string& path, std::vector<UInt8>& out, std::uint64_t most) {
	const HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		return false;
	}
	LARGE_INTEGER size{};
	GetFileSizeEx(file, &size);
	const std::uint64_t take = static_cast<std::uint64_t>(size.QuadPart) < most ? static_cast<std::uint64_t>(size.QuadPart) : most;
	out.resize(static_cast<std::size_t>(take));
	DWORD got = 0;
	const bool ok = take == 0 || (ReadFile(file, out.data(), static_cast<DWORD>(take), &got, nullptr) && got == take);
	CloseHandle(file);
	return ok;
}

// A plugin mapped for reading; the view is closed with the object.
struct Mapped {
	HANDLE file = INVALID_HANDLE_VALUE, mapping = nullptr;
	const UInt8* data = nullptr;
	std::size_t size = 0;
	bool Open(const std::string& path) {
		file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
		if (file == INVALID_HANDLE_VALUE) {
			return false;
		}
		LARGE_INTEGER length{};
		GetFileSizeEx(file, &length);
		mapping = CreateFileMappingA(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
		data = mapping != nullptr ? static_cast<const UInt8*>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0)) : nullptr;
		size = static_cast<std::size_t>(length.QuadPart);
		return data != nullptr;
	}
	~Mapped() {
		if (data != nullptr) {
			UnmapViewOfFile(data);
		}
		if (mapping != nullptr) {
			CloseHandle(mapping);
		}
		if (file != INVALID_HANDLE_VALUE) {
			CloseHandle(file);
		}
	}
};

// The active plugins with what the load order and the fingerprint need of each. Plugins.txt lies with the user's
// local settings, or beside the game when the game keeps its settings there.
bool ActivePlugins(const std::string& data, std::vector<ll::PluginFile>& files, bool strict = false) {
	char local[MAX_PATH] = {};
	std::vector<UInt8> text;
	const bool found = (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, local)) &&
	                    ReadWhole(std::string(local) + "\\Oblivion\\Plugins.txt", text, 1 << 20)) ||
	                   ReadWhole("Plugins.txt", text, 1 << 20);
	if (!found) {
		return false;
	}
	for (const std::string& name : ll::PluginNames(std::string_view(reinterpret_cast<const char*>(text.data()), text.size()))) {
		WIN32_FILE_ATTRIBUTE_DATA info{};
		std::vector<UInt8> head;
		if (!GetFileAttributesExA((data + name).c_str(), GetFileExInfoStandard, &info) || !ReadWhole(data + name, head, 12) || head.size() < 12) {
			if (strict) return false;
			continue;  // listed and not there: the game leaves it out too
		}
		ll::PluginFile file;
		file.name = name;
		file.esm = (ll::U32(head.data() + 8) & ll::kFlagEsm) != 0;
		file.written = (static_cast<std::uint64_t>(info.ftLastWriteTime.dwHighDateTime) << 32) | info.ftLastWriteTime.dwLowDateTime;
		file.size = (static_cast<std::uint64_t>(info.nFileSizeHigh) << 32) | info.nFileSizeLow;
		files.push_back(file);
	}
	ll::SortLoadOrder(files);
	return !files.empty();
}

// Every loose file under a folder of Data that the lists ask about, as a lower-case path from Data.
void LooseFiles(const std::string& data, const std::string& folder, std::unordered_set<std::string>& out) {
	WIN32_FIND_DATAA found{};
	const HANDLE find = FindFirstFileA((data + folder + "*").c_str(), &found);
	if (find == INVALID_HANDLE_VALUE) {
		return;
	}
	do {
		if (found.cFileName[0] == '.' && (found.cFileName[1] == 0 || (found.cFileName[1] == '.' && found.cFileName[2] == 0))) {
			continue;
		}
		if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
			LooseFiles(data, folder + found.cFileName + "\\", out);
			continue;
		}
		std::string path = ll::Lower(folder + found.cFileName);
		if (ll::AskedAbout(path)) {
			out.insert(std::move(path));
		}
	} while (FindNextFileA(find, &found));
	FindClose(find);
}

// The archives in Data: their asked-about files into `out`.
void ArchiveFiles(const std::string& data, std::unordered_set<std::string>& out) {
	WIN32_FIND_DATAA found{};
	const HANDLE find = FindFirstFileA((data + "*.bsa").c_str(), &found);
	if (find == INVALID_HANDLE_VALUE) {
		return;
	}
	do {
		std::vector<UInt8> bytes;
		if (!ReadWhole(data + found.cFileName, bytes, 36)) {
			continue;
		}
		const std::uint64_t names = ll::ArchiveNamesSize(bytes.data(), bytes.size());
		if (names == 0 || names > (64u << 20) || !ReadWhole(data + found.cFileName, bytes, names)) {
			continue;
		}
		ll::ArchiveFiles(bytes.data(), bytes.size(), [&](std::string path) {
			if (ll::AskedAbout(path)) {
				out.insert(std::move(path));
			}
		});
	} while (FindNextFileA(find, &found));
	FindClose(find);
}

// slowLODGen's merged cell meshes (LodListLogic.h, "a generator's merged cell meshes"): for every cell MergedLOD.esm
// has a mesh for, the generator's own file in Data\\DistantLOD is read and, when it still says what the lists say,
// served in place of the lists' rows - one object for the cell's buildings instead of one each. A cell whose file no
// longer fits (a mod added, moved or removed something there since the generator ran) keeps the lists' rows, and so does
// one whose merged mesh is not there any more: its buildings would be missing from the view.
void KeepMergedCells(const std::string& data, const std::vector<std::string>& order, const std::unordered_set<std::string>& exists,
                     const ll::Builder& builder, ll::Lists& lists) {
	const auto plugin = std::find(order.begin(), order.end(), "mergedlod.esm");
	if (plugin == order.end()) {
		return;
	}
	const UInt32 index = static_cast<UInt32>(plugin - order.begin());
	std::map<std::string, UInt32> worldByName;
	for (const auto& [formId, world] : lists.worlds) {
		worldByName[ll::Lower(world.editorId)] = formId;
	}
	UInt32 kept = 0, noFile = 0, noMesh = 0, moved = 0, counts[6] = {};
	builder.BasesOfFile(index, [&](UInt32 formId, const std::string& model) {
		std::string world;
		std::int32_t x = 0, y = 0;
		if (!ll::MergedCellOfModel(model, world, x, y) || worldByName.count(world) == 0) {
			return;
		}
		if (exists.count(ll::DistantFile(ll::BaseKind::kStatic, model)) == 0) {
			++noMesh;
			return;
		}
		const ll::CellKey key{worldByName[world], x, y};
		const auto mine = lists.cells.find(key);
		const auto cell = g_cells.find(key);
		char name[200];
		std::snprintf(name, sizeof(name), "DistantLOD\\%s_%d_%d.lod", lists.worlds[key.world].editorId.c_str(), static_cast<int>(x), static_cast<int>(y));
		std::vector<UInt8> file;
		std::vector<ll::FileRow> rows;
		std::vector<std::pair<UInt32, ll::Row>> served;
		if (mine == lists.cells.end() || cell == g_cells.end() || !ReadWhole(data + name, file, 4u << 20) || !ll::ReadCellFile(file.data(), file.size(), rows)) {
			++noFile;
			return;
		}
		const ll::MergeFit fit = ll::FitsMergedFile(mine->second, rows, x, y, formId, &served);
		++counts[static_cast<int>(fit)];
		if (fit == ll::MergeFit::kFits) {
			cell->second = ll::CellFile(served);
			moved += cell->second != file ? 1u : 0u;
			++kept;
		}
	});
	g_log("Lod lists: slowLODGen's merged meshes - %u cells take the generator's file (one mesh for the cell's buildings), %u of them with the form ids of today's load order; not taken: %u with "
	      "rows that changed, %u with a new tree, %u where the merged mesh would stand elsewhere, %u with too few left, %u without a merged row, "
	      "%u without a readable file, %u whose mesh is missing. Those cells keep the rows of the load order, merged by [Route] LodMerge when it is on",
	      kept, moved, counts[static_cast<int>(ll::MergeFit::kRowsChanged)], counts[static_cast<int>(ll::MergeFit::kTreeLeftOver)],
	      counts[static_cast<int>(ll::MergeFit::kPlaceChanged)], counts[static_cast<int>(ll::MergeFit::kTooFew)],
	      counts[static_cast<int>(ll::MergeFit::kNoMergedRow)], noFile, noMesh);
}

// Builds the lists into g_cells and g_worlds. False with a logged reason when a plugin cannot be read; then
// nothing of the game is changed.
bool Build(const std::string& data, const std::vector<ll::PluginFile>& files, const std::unordered_set<std::string>& exists, bool useMerged) {
	std::vector<std::string> order;
	for (const ll::PluginFile& file : files) {
		order.push_back(ll::Lower(file.name));
	}
	std::vector<Mapped> maps(files.size());
	std::vector<ll::Header> headers(files.size());
	std::vector<std::vector<UInt8>> tables(files.size());
	ll::Builder builder;
	ll::WalkCounts total;
	for (std::size_t i = 0; i < files.size(); ++i) {
		if (!maps[i].Open(data + files[i].name)) {
			g_log("Lod lists: NOT built - %s could not be mapped (error %lu)", files[i].name.c_str(), GetLastError());
			return false;
		}
		headers[i] = ll::ReadHeader(maps[i].data, maps[i].size);
		if (!headers[i].valid || !ll::IndexTable(headers[i], order, i, tables[i])) {
			g_log("Lod lists: NOT built - %s is not a plugin or names a master that is not active", files[i].name.c_str());
			return false;
		}
		const ll::WalkCounts counts = ll::Walk(maps[i].data, maps[i].size, headers[i], tables[i], builder);
		total.packedRead += counts.packedRead;
		total.packedUnreadable += counts.packedUnreadable;
		total.truncated = total.truncated || counts.truncated;
	}
	const UInt32 distant = builder.ChooseDistant([&](const std::string& path) { return exists.count(path) != 0; });
	for (std::size_t i = files.size(); i-- > 0;) {
		builder.BeginFile(static_cast<UInt32>(i));
		const ll::WalkCounts counts = ll::Walk(maps[i].data, maps[i].size, headers[i], tables[i], builder);
		total.packedRead += counts.packedRead;
		total.packedUnreadable += counts.packedUnreadable;
	}
	ll::Lists& lists = builder.Finish();
	std::size_t bytes = 0;
	for (const auto& [key, rows] : lists.cells) {
		if (lists.worlds[key.world].hasParent) {
			continue;  // a child worldspace shows its parent's distant view (the game asks with the parent)
		}
		std::vector<UInt8>& cell = g_cells[key];
		cell = ll::CellFile(rows);
		bytes += cell.size();
		g_worlds.insert(key.world);
	}
	if (useMerged) {
		KeepMergedCells(data, order, exists, builder, lists);
	}
	g_log("Lod lists: built from %u plugins - %u base objects, %u of them show in the distance; %u placements, %u cells of %u worldspaces kept "
	      "(%u KB; %u overrides, %u compressed records read, %u broken ones left out%s)",
	      static_cast<unsigned>(files.size()), static_cast<unsigned>(builder.BaseCount()), distant, lists.placements,
	      static_cast<unsigned>(g_cells.size()), static_cast<unsigned>(g_worlds.size()), static_cast<unsigned>(bytes >> 10),
	      static_cast<unsigned>(builder.OverrideCount()), total.packedRead, total.packedUnreadable, total.truncated ? ", a plugin's sizes ran past its end" : "");
	return true;
}

// --- what the game's reader is handed instead of a file ------------------------------------------------------------

struct MemoryFile;
using ReadFn = UInt32(__cdecl*)(MemoryFile* file, void* buffer, UInt32 bytes, UInt32* sizes, UInt32 count);

// The reader's view of a file object, and behind it a cell's bytes.
struct MemoryFile {
	void** vtable;        // +0x00
	ReadFn read;          // +0x04
	UInt8 unused[0x1C];   // +0x08
	UInt8 good;           // +0x24
	UInt8 pad[3];
	const UInt8* bytes;
	UInt32 size;
	UInt32 at;
};
static_assert(offsetof(MemoryFile, read) == 0x04 && offsetof(MemoryFile, good) == 0x24, "the reader's offsets");

UInt32 __cdecl MemoryRead(MemoryFile* file, void* buffer, UInt32 bytes, UInt32* /*sizes*/, UInt32 /*count*/) {
	const UInt32 take = bytes < file->size - file->at ? bytes : file->size - file->at;
	std::memcpy(buffer, file->bytes + file->at, take);
	file->at += take;
	return take;
}

void* __fastcall MemoryDelete(MemoryFile* file, void* /*edx*/, UInt32 /*flags*/) {
	delete file;
	return nullptr;
}

void __fastcall MemoryOpen(MemoryFile* file, void* /*edx*/, UInt32 /*a*/, UInt32 /*b*/) {
	file->good = 1;
}

void __fastcall MemorySeek(MemoryFile* file, void* /*edx*/, SInt32 offset, SInt32 /*fromCurrent*/) {
	const long long to = static_cast<long long>(file->at) + offset;
	file->at = to < 0 ? 0 : to > file->size ? file->size : static_cast<UInt32>(to);
}

// A slot the reader does not use: called, it would be a reading of the reader that is wrong. Said once, and the
// process stops where the cause is instead of somewhere after it.
void __cdecl MemoryUnexpected() {
	if (g_log != nullptr) {
		g_log("Lod lists: the game called a part of the file object the reader was not read to use - stopping");
	}
	TerminateProcess(GetCurrentProcess(), 0xDEAD10D);
}

void* g_memoryVtable[8] = {reinterpret_cast<void*>(&MemoryDelete),     reinterpret_cast<void*>(&MemoryUnexpected),
                           reinterpret_cast<void*>(&MemoryUnexpected), reinterpret_cast<void*>(&MemorySeek),
                           reinterpret_cast<void*>(&MemoryUnexpected), reinterpret_cast<void*>(&MemoryUnexpected),
                           reinterpret_cast<void*>(&MemoryOpen),       reinterpret_cast<void*>(&MemoryUnexpected)};

const std::vector<UInt8>* CellOf(const void* world, SInt32 x, SInt32 y) {
	if (world == nullptr) {
		return nullptr;
	}
	const UInt32 formId = *reinterpret_cast<const UInt32*>(reinterpret_cast<const UInt8*>(world) + kFormId);
	const auto found = g_cells.find({formId, x, y});
	return found != g_cells.end() ? &found->second : nullptr;
}

// --- the hooks -----------------------------------------------------------------------------------------------------

// In place of FileFinder::Exist in QueueCellLoad: whether the lists hold the cell. The whole of eax is tested.
UInt32 __cdecl CellExists(const UInt8* cellData) {
	const void* world = *reinterpret_cast<void* const*>(cellData + 0x08);
	return CellOf(world, *reinterpret_cast<const SInt32*>(cellData), *reinterpret_cast<const SInt32*>(cellData + 0x04)) != nullptr ? 1 : 0;
}

// In place of TESWorldSpace::LoadDistant3DForCell: the cell's rows go through the game's own reader.
bool __fastcall LoadCell(void* world, void* /*edx*/, SInt32 x, SInt32 y, void* map, UInt32 what, void* file) {
	if (file != nullptr) {
		// The task's own file (none has the name; were there one, it is closed here as the reader would have).
		using DeleteFn = void*(__fastcall*)(void*, void*, UInt32);
		reinterpret_cast<DeleteFn>((*reinterpret_cast<void***>(file))[0])(file, nullptr, 1);
	}
	const std::vector<UInt8>* cell = CellOf(world, x, y);
	if (cell == nullptr || map == nullptr) {
		return false;
	}
	MemoryFile* memory = new MemoryFile{};
	memory->vtable = g_memoryVtable;
	memory->read = &MemoryRead;
	memory->bytes = cell->data();
	memory->size = static_cast<UInt32>(cell->size());
	InterlockedIncrement(&g_served);
	using ReaderFn = bool(__cdecl*)(MemoryFile*, void*, UInt32);
	return reinterpret_cast<ReaderFn>(kReader)(memory, map, what);  // deletes `memory` at its end
}

// In place of TESWorldSpace::GetCellHasLODObjects: by the lists for a worldspace that has them, the game's own
// answer for any other.
bool __fastcall HasObjects(void* world, void* edx, SInt32 x, SInt32 y) {
	const UInt32 formId = *reinterpret_cast<const UInt32*>(reinterpret_cast<const UInt8*>(world) + kFormId);
	if (g_worlds.count(formId) == 0) {
		using Fn = bool(__fastcall*)(void*, void*, SInt32, SInt32);
		return reinterpret_cast<Fn>(g_hasObjectsOriginal)(world, edx, x, y);
	}
	return g_cells.count({formId, static_cast<SInt16>(x), static_cast<SInt16>(y)}) != 0;
}

bool PatchExistSite() {
	// push esi; call CellExists; add esp,4; nops - in place of the virtual call's 16 bytes, eax the answer as before.
	UInt8 patch[sizeof(kExistBytes)];
	std::memset(patch, 0x90, sizeof(patch));
	patch[0] = 0x56;
	patch[1] = 0xE8;
	const UInt32 relative = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&CellExists)) - (kExistSite + 6);
	std::memcpy(patch + 2, &relative, 4);
	patch[6] = 0x83;
	patch[7] = 0xC4;
	patch[8] = 0x04;
	return SafeWrite(kExistSite, patch, sizeof(patch));
}

}  // namespace

bool ActivePluginFingerprint(UInt64& value) {
	std::vector<ll::PluginFile> files;
	if (!ActivePlugins("Data\\", files, true)) return false;
	ll::Fingerprint hash;
	bool haveMaster = false;
	for (const auto& file : files) {
		// Mod managers can restore a timestamp to retain the load order after replacing a file.
		const HANDLE handle = CreateFileA(("Data\\" + file.name).c_str(), FILE_READ_ATTRIBUTES,
		                                  FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
		                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (handle == INVALID_HANDLE_VALUE) return false;
		FILE_BASIC_INFO basic{};
		BY_HANDLE_FILE_INFORMATION id{};
		const bool ok = GetFileInformationByHandleEx(handle, FileBasicInfo, &basic, sizeof(basic)) &&
		                GetFileInformationByHandle(handle, &id);
		CloseHandle(handle);
		if (!ok) return false;
		if (_stricmp(file.name.c_str(), "Oblivion.esm") == 0) haveMaster = true;
		hash.Add(file.name);
		hash.Add(file.esm);
		hash.Add(file.written);
		hash.Add(file.size);
		hash.Add(basic.ChangeTime.QuadPart);
		hash.Add(id.dwVolumeSerialNumber);
		hash.Add(id.nFileIndexHigh);
		hash.Add(id.nFileIndexLow);
	}
	value = hash.Value();
	return haveMaster;
}

void InstallLodLists(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	if (GetPrivateProfileIntA("Route", "LodLists", 0, iniPath) == 0) {
		return;
	}
	g_log = log;
	LARGE_INTEGER start;
	QueryPerformanceCounter(&start);
	if (!Verify(kNamePush, kNamePushBytes, sizeof(kNamePushBytes)) || !Verify(kExistSite, kExistBytes, sizeof(kExistBytes)) ||
	    !Verify(kReader, kReaderBytes, sizeof(kReaderBytes))) {
		log("Lod lists: NOT on - 0x004BD57F, 0x004BD59B or 0x004D16D0 is not the game's own code");
		return;
	}
	const std::string data = "Data\\";
	std::vector<ll::PluginFile> files;
	if (!ActivePlugins(data, files)) {
		log("Lod lists: NOT on - Plugins.txt or the plugins it names could not be read");
		return;
	}
	std::unordered_set<std::string> exists;
	ArchiveFiles(data, exists);
	LooseFiles(data, "Meshes\\", exists);
	LooseFiles(data, "Textures\\Trees\\Billboards\\", exists);
	const double scanMs = Ms(start);
	if (!Build(data, files, exists, GetPrivateProfileIntA("Route", "LodListsMerged", 1, iniPath) != 0)) {
		log("Lod lists: NOT on - the game reads the distant view's files as before");
		return;
	}
	const double builtMs = Ms(start);
	// The two entries first: until the site in QueueCellLoad is patched no task reaches them with a cell of the lists'.
	if (!InstallEntryDetour("TESWorldSpace::LoadDistant3DForCell 0x004F1990 (lod lists)", kLoadCell, kLoadCellBytes, sizeof(kLoadCellBytes),
	                        reinterpret_cast<const void*>(&LoadCell), &g_loadCellOriginal, log, DetourRole::Route) ||
	    !InstallEntryDetour("TESWorldSpace::GetCellHasLODObjects 0x004F0DA0 (lod lists)", kHasObjects, kHasObjectsBytes, sizeof(kHasObjectsBytes),
	                        reinterpret_cast<const void*>(&HasObjects), &g_hasObjectsOriginal, log, DetourRole::Route)) {
		log("Lod lists: NOT on - an entry is taken; a cell's distant view may stay empty this session, turn [Route] LodLists off");
		return;
	}
	const UInt32 pointer = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(g_nameFormat));
	if (!PatchExistSite() || !SafeWrite(kNamePush + 1, &pointer, 4)) {
		log("Lod lists: NOT on - the loader's file check could not be patched");
		return;
	}
	log("Lod lists: on - the distant view's placements come from the load order (%u plugins), not from Data\\DistantLOD; %.0f ms at the "
	    "start (%.0f the look at the archives and loose files, %.0f the plugins)",
	    static_cast<unsigned>(files.size()), Ms(start), scanMs, builtMs - scanMs);
}

}  // namespace obng::plugin
