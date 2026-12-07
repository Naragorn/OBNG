// [Fix] InventoryScriptWalk's stub (plugin/src/InventoryScriptWalkStub.h): the exact bytes the item script call
// at 0x0048E89B is sent to - the walk's frame and stack handed to the callee, the arguments for Run left where the
// walk pushed them, popped as Run pops them - and the refusal when the room is too small.

#include "Check.h"
#include "InventoryScriptWalkStub.h"

#include <cstdint>
#include <cstring>

int main() {
	using obng::plugin::BuildInventoryScriptWalkStub;

	Section("The stub's bytes");
	{
		UInt8 code[32];
		std::memset(code, 0xCC, sizeof(code));
		constexpr UInt32 kBase = 0x20000000;
		constexpr UInt32 kCallee = 0x10001000;
		const UInt32 size = BuildInventoryScriptWalkStub(code, sizeof(code), kBase, kCallee);
		const UInt32 rel = kCallee - (kBase + 12);
		const UInt8 want[] = {
		    0x8D, 0x44, 0x24, 0x14,  // lea eax,[esp+14h]: the walk's esp once Run's four arguments are popped
		    0x50,                    // push eax: the frame
		    0x55,                    // push ebp: the kept stack
		    0x51,                    // push ecx: the script
		    0xE8, static_cast<UInt8>(rel), static_cast<UInt8>(rel >> 8), static_cast<UInt8>(rel >> 16), static_cast<UInt8>(rel >> 24),
		    0x83, 0xC4, 0x0C,  // add esp,0Ch: the callee is cdecl
		    0xC2, 0x10, 0x00,  // ret 10h: Run's four arguments, as Run pops them
		};
		Check(size == sizeof(want), "18 bytes");
		Check(std::memcmp(code, want, sizeof(want)) == 0, "lea, three pushes, the call, the cleanup, ret 10h");
		Check(code[sizeof(want)] == 0xCC, "nothing written past them");
	}

	Section("Too little room: refused");
	{
		UInt8 code[10];
		Check(BuildInventoryScriptWalkStub(code, sizeof(code), 0x1000, 0x2000) == 0, "0 for a buffer that cannot hold it");
	}

	return Failures();
}
