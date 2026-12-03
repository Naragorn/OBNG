// The fade node's extra data lookup without the lock against NiObjectNET::GetExtraData 0x006FF9C0 itself
// (tests/ExeImage.h): random objects - sorted arrays as the game keeps them, and unsorted ones - and random keys;
// the same entry, or none, from both. The original's three imports (EnterCriticalSection, GetCurrentThreadId,
// LeaveCriticalSection: the pointers at 0x00A2806C, 0x00A2808C, 0x00A28074) are given stand-ins that count.

#include <sys/mman.h>

#include <algorithm>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "Check.h"
#include "ExeImage.h"
#include "engine/scene/ExtraDataFindLogic.h"

namespace image = obng::tests::exe_image;
using namespace obng::engine::scene::extra_data_find;
using namespace obng::test;

namespace {

constexpr std::uint32_t kGetExtraData = 0x006FF9C0;
constexpr std::uint32_t kImportEnter = 0x00A2806C, kImportThreadId = 0x00A2808C, kImportLeave = 0x00A28074;

using GetExtraDataFn = std::uint32_t(__thiscall*)(void* object, const char* key);

struct Entry {
	std::uint32_t pad[2];
	const char* name;  // +0x08
};
struct Object {
	std::uint32_t pad[4];
	std::uint32_t entries;  // +0x10
	std::uint16_t count;    // +0x14
	std::uint16_t pad16;
};
static_assert(offsetof(Entry, name) == 0x08 && offsetof(Object, entries) == 0x10 && offsetof(Object, count) == 0x14, "the fields as read");

int g_entered = 0, g_left = 0;
void __stdcall Enter(void*) { ++g_entered; }
void __stdcall Leave(void*) { ++g_left; }
std::uint32_t __stdcall ThreadId() { return 7; }

struct Port {
	std::uint32_t Count(Handle object) { return reinterpret_cast<Object*>(object)->count; }
	Handle Entry(Handle object, std::uint32_t index) { return reinterpret_cast<std::uint32_t*>(reinterpret_cast<Object*>(object)->entries)[index]; }
	const char* Name(Handle entry) { return reinterpret_cast<::Entry*>(entry)->name; }
};

template <class T>
std::uint32_t H(T* p) { return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(p)); }

}  // namespace

int main() {
	std::setvbuf(stdout, nullptr, _IONBF, 0);
	std::string where;
	if (!image::Map(&where)) {
		std::printf("SKIPPED: Oblivion.exe not available at %s (set OBNG_ORACLE_EXE)\n", where.c_str());
		return 77;
	}
	const unsigned char entryBytes[] = {0x83, 0x7C, 0x24, 0x04, 0x00, 0x53, 0x8B, 0xD9, 0x75, 0x06};
	const unsigned char nameBytes[] = {0x8B, 0x41, 0x08, 0xC3};
	const unsigned char siteBytes[] = {0x68, 0x90, 0xFA, 0xA3, 0x00, 0x8B, 0xCE, 0xE8, 0x56, 0xEE, 0x25, 0x00};
	if (!image::BytesAre(kGetExtraData, entryBytes, sizeof(entryBytes)) || !image::BytesAre(0x00452A60, nameBytes, sizeof(nameBytes)) ||
	    !image::BytesAre(0x004A0B5E, siteBytes, sizeof(siteBytes)) || std::strcmp(reinterpret_cast<const char*>(0x00A3FA90), "MAL") != 0) {
		std::printf("SKIPPED: %s is not the reference build at the functions under test\n", where.c_str());
		return 77;
	}
	if (mprotect(reinterpret_cast<void*>(image::kRdataStart), image::kRdataSize, PROT_READ | PROT_WRITE) != 0) {
		std::printf("  the image's imports could not be made writable\n");
		return 1;
	}
	*reinterpret_cast<std::uint32_t*>(kImportEnter) = H(&Enter);
	*reinterpret_cast<std::uint32_t*>(kImportThreadId) = H(&ThreadId);
	*reinterpret_cast<std::uint32_t*>(kImportLeave) = H(&Leave);
	mprotect(reinterpret_cast<void*>(image::kRdataStart), image::kRdataSize, PROT_READ);

	Section("The search against NiObjectNET::GetExtraData 0x006FF9C0");
	std::mt19937 random(20261203);
	const std::vector<std::string> pool = {"MAL", "BSX", "Prn", "UPB", "Blood", "Zone", "billboard", "MA", "MALX", "", "a", "\xC4x", "M", "zz", "Bone", "LOD"};
	const auto original = reinterpret_cast<GetExtraDataFn>(static_cast<std::uintptr_t>(kGetExtraData));
	Port port;
	int cases = 0, same = 0, found = 0, unsortedCases = 0;
	for (int round = 0; round < 40000; ++round) {
		std::vector<std::string> names;
		const std::uint32_t n = random() % 9;
		for (std::uint32_t i = 0; i < n; ++i) {
			names.push_back(pool[random() % pool.size()]);
		}
		const bool sorted = random() % 4 != 0;
		if (sorted) {
			std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) { return Compare(a.c_str(), b.c_str()) < 0; });
		}
		unsortedCases += sorted ? 0 : 1;
		std::vector<Entry> entries(n);
		std::vector<std::uint32_t> array(n + 1);
		for (std::uint32_t i = 0; i < n; ++i) {
			entries[i].name = names[i].c_str();
			array[i] = H(&entries[i]);
		}
		Object object{};
		object.entries = H(array.data());
		object.count = static_cast<std::uint16_t>(n);
		const char* key = random() % 16 == 0 ? nullptr : pool[random() % pool.size()].c_str();
		const std::uint32_t want = original(&object, key);
		const std::uint32_t got = Find(port, H(&object), key);
		++cases;
		same += want == got ? 1 : 0;
		found += want != 0 ? 1 : 0;
	}
	std::printf("  %d lookups, %d of them found, %d in unsorted arrays; the original entered the lock %d times and left it %d times\n", cases, found,
	            unsortedCases, g_entered, g_left);
	Check(same == cases, "the same entry, or none, as the original for every object and key");
	Check(found > 5000 && cases - found > 5000 && unsortedCases > 5000, "the cases cover found, not found and unsorted arrays");
	Check(g_entered == g_left && g_entered > 30000 && g_entered < cases, "the original takes the lock for every key but a null one");
	return Failures();
}
