// Run the reflection filter as x86, including the game's conditional jump around it.
// A pass list is shared by the water and the main view. Only the water may skip a record.
#include "Check.h"
#include "Lighting30Reflection.h"

#include <sys/mman.h>

#include <cstring>

namespace obng::plugin {

namespace {

using namespace lighting30_reflection;
UInt32 mismatch = 0;
bool writable = true;
unsigned writes = 0;

}  // namespace

bool Verify(UInt32 address, const UInt8* bytes, UInt32 size) {
	const bool guard = address == kGuard && size == sizeof(kExpected) && bytes == kExpected;
	const bool keep = address == kKeep && size == sizeof(kKeepBytes) && bytes == kKeepBytes;
	return (guard || keep) && address != mismatch;
}

bool SafeWrite(UInt32 address, const void* bytes, UInt32 size) {
	++writes;
	return writable && address == kSite && size == kSkip - kSite && std::memcmp(bytes, kFilter, size) == 0;
}

void CheckInstall() {
	Section("Only install on a matching game");
	mismatch = kGuard;
	Check(!Install() && writes == 0, "another hook on the water check stays untouched");
	mismatch = kKeep;
	Check(!Install() && writes == 0, "a changed branch destination also refuses the patch");
	mismatch = 0;
	writable = false;
	Check(!Install() && writes == 1, "a refused write cannot enable the new shadow records");
	writable = true;
	Check(Install() && writes == 2, "one write confined to the reflection filter");
}

}  // namespace obng::plugin

namespace {

using namespace obng::plugin::lighting30_reflection;
using Filter = unsigned (*)(unsigned pass, unsigned reflection);

bool Matches(Filter skip, bool patched) {
	for (unsigned id = 0; id <= 0xFFFF; ++id) {
		const bool original = (id >= 0x168 && id <= 0x17A && id != 0x16E && id != 0x16F) || id == 0x17B;
		const bool added = patched && id >= 0x14E && id <= 0x151;
		if (skip(id, 0) != 0 || skip(id, 1) != (original || added)) {
			std::printf("  first differing pass 0x%04X\n", id);
			return false;
		}
	}
	return true;
}

// The same register and flags as at 0x007ADA0F. The two exits return 1 (skip) or 0 (keep).
bool Run(const UInt8* filter, bool patched) {
	constexpr UInt8 enter[] = {
	    0x56,                          // push esi
	    0x8B, 0x74, 0x24, 0x08,        // mov esi,[esp+8]
	    0x83, 0x7C, 0x24, 0x0C, 0x00,  // cmp dword ptr [esp+0Ch],0
	};
	constexpr UInt8 skip[] = {0xB8, 1, 0, 0, 0, 0x5E, 0xC3};
	constexpr UInt8 keep[] = {0x31, 0xC0, 0x5E, 0xC3};
	constexpr auto size = sizeof(enter) + (0x7ADA44 - 0x7ADA0F) + sizeof(keep);
	void* memory = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (memory == MAP_FAILED) {
		return false;
	}
	std::memcpy(memory, enter, sizeof(enter));
	auto* gate = static_cast<UInt8*>(memory) + sizeof(enter);
	std::memcpy(gate, kExpected + (0x7ADA0F - kGuard), 2);
	std::memcpy(gate + 2, filter, sizeof(kFilter));
	std::memcpy(gate + (0x7ADA32 - 0x7ADA0F), skip, sizeof(skip));
	std::memcpy(gate + (0x7ADA44 - 0x7ADA0F), keep, sizeof(keep));
	const bool ok = mprotect(memory, size, PROT_READ | PROT_EXEC) == 0 && Matches(reinterpret_cast<Filter>(memory), patched);
	munmap(memory, size);
	return ok;
}

}  // namespace

int main() {
	obng::plugin::CheckInstall();
	Section("BSShaderAccumulator::RegisterObject 0x007AD270, every 16-bit pass in both views");
	Check(Run(kExpected + (kSite - kGuard), false), "the game's filter preserves both land exceptions");
	Check(Run(kFilter, true), "only reflections omit Lighting30 actor shadows, every other decision stays the game's");
	return Failures();
}
