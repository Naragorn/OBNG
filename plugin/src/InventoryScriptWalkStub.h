#pragma once
// [Fix] InventoryScriptWalk: the bytes of the stub the item script call at 0x0048E89B is sent to (the shape and why
// in InventoryScriptWalkLogic.h). Kept apart from the install so a test checks them byte for byte.
//
// Entered as Script::Run 0x004FBE00 was (ecx the script; the temp reference, the locals, the owner and 0 pushed;
// ebp the walk's kept stack), it calls `callee` - bool __cdecl (void* script, UInt32 stack, UInt32 frame), frame
// being the walk's esp once Run's arguments are popped - and leaves as Run does: al the result, ret 10h.
//   lea eax,[esp+14h]; push eax; push ebp; push ecx; call callee; add esp,0Ch; ret 10h

#include "CodeWriter.h"
#include "Types.h"

namespace obng::plugin {

// Returns the bytes written, 0 when `capacity` is too small.
inline UInt32 BuildInventoryScriptWalkStub(UInt8* buffer, UInt32 capacity, UInt32 base, UInt32 callee) {
	CodeWriter w(buffer, capacity, base);
	w.LoadEffectiveAddressEax(0x14);
	w.PushEax();
	w.Byte(0x55);  // push ebp
	w.PushEcx();
	w.CallRelative(callee);
	w.AddStackPointer(0x0C);
	w.ReturnAndPop(0x10);
	return w.Overflowed() ? 0 : w.Size();
}

}  // namespace obng::plugin
