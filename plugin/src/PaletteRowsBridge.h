#pragma once

#include "CodeWriter.h"
#include "engine/render/PaletteRows.h"

namespace obng::plugin::palette_bridge {
namespace port = engine::render::palette::engine;
using Handle = engine::render::palette::Handle;

struct Plan {
	static constexpr Handle kStub = 40;
	bool shadow;
	Handle Site() const { return shadow ? port::kFinish : port::kLoop; }
	Handle Length() const { return shadow ? 10 : 6; }

	bool Emit(UInt8* buffer, Handle size, Handle base, Handle callback) const {
		if (!port::Original()) return false;
		CodeWriter code(buffer,size,base);
		// 0x007657E9 supplies EAX (bind records) to 0x00765804. A
		// refusal must recover that register before entering the loop.
		code.Byte(0x8b); code.Byte(0xcc);  // mov ecx,esp
		if (!shadow) code.PushEax();
		code.CallRelative(callback);
		if (!shadow) {
			code.Byte(0x84); code.Byte(0xc0);  // test al,al
			code.Byte(0x58);                   // pop eax
			code.JumpIfNotEqualRelative(port::kFinish);
		}
		code.Bytes(static_cast<const UInt8*>(port::su::Pointer(Site())), Length());
		code.JumpRelative(Site()+Length());
		return !code.Overflowed();
	}

	template<class Write>
	bool Apply(Handle base, Write write) const {
		if (!base || !port::Original()) return false;
		UInt8 bytes[10];
		CodeWriter code(bytes,Length(),Site());
		code.JumpRelative(base);
		code.Nop(Length()-5);
		return !code.Overflowed() && write(Site(),bytes,Length());
	}
};
}  // namespace obng::plugin::palette_bridge
