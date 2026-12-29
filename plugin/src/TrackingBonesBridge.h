#pragma once

// x86 port for the nullable lookups in Actor::ProcessTracking and
// BSFaceGenAnimationData::UpdateTracking. No cached node or added virtual call.
#include "CodeWriter.h"
#include "engine/diagnostics/ImageSpan.h"
#include <cstdint>
#include <cstring>

namespace obng::plugin::tracking {
using Handle = std::uint32_t;
struct Site { Handle at, length; };

// Read in 1.2.416. The two +0x58 lookups at 0x00603560/72 use the
// same receiver returned by the preceding call. The virtual layout
// agrees with 0x0070AC00. Parent +0x1C agrees independently with the
// name walk at 0x0054B585 and the spine loop at 0x0047CB18.
enum Guard : Handle { NonAccum, Spine, Ancestors, Parent, Rotation, Head, Count };
inline constexpr Site sites[Count]{
	{0x00603562,6}, {0x00603574,6}, {0x00603BFC,6},
	{0x00603C09,5}, {0x00603C8A,6}, {0x0054B170,18}
};
constexpr Handle kActorDone = 0x00603C95;  // no process, no root and no face all return here
constexpr Handle kFaceFalse = 0x0054B022;  // dead actor return, after restoring EBP, EBX, EDI
constexpr Handle kSlot = 128, kSize = Count * kSlot;
static_assert(sizeof(Handle) == 4 && sites[Head].length == 6 * 3);
static_assert(sites[Rotation].at + sites[Rotation].length + 5 == kActorDone);

inline const UInt8* Original(Handle address) {
	return reinterpret_cast<const UInt8*>(static_cast<std::uintptr_t>(address));
}

inline bool OriginalBody() {
	using engine::diagnostics::MatchesImage;
	return MatchesImage(0x00603500, 0x00603C9F, 0x142f2868u) &&
	       MatchesImage(0x0054B010, 0x0054B3E0, 0x10873123u);
}

inline void Check(CodeWriter& code, UInt8 reg, Handle missing) {
	code.Byte(0x85);
	code.Byte(static_cast<UInt8>(0xc0 + reg * 9));  // test reg, reg
	code.JumpIfEqualRelative(missing);
}

inline void CountCase(CodeWriter& code, Handle counter) {
	if (!counter) return;
	code.Byte(0xf0); code.Byte(0xff); code.Byte(0x05);  // lock inc dword ptr [counter]
	code.DWord(counter);
}

inline void Walk(CodeWriter& code, Guard guard, Handle missing) {
	const auto site = sites[guard];
	const auto* bytes = Original(site.at);
	switch (guard) {
		case NonAccum: case Spine:
			Check(code, 0, missing);  // EAX, before loading the vtable
			code.Bytes(bytes, site.length);
			break;
		case Ancestors: case Parent:
			code.Bytes(bytes, 3);  // ECX = NonAccum's current parent
			Check(code, 1, missing);
			code.Bytes(bytes + 3, site.length - 3);
			if (guard == Ancestors) Check(code, 1, missing);  // grandparent
			break;
		case Rotation:
			code.Bytes(bytes, site.length);  // includes fstp [esp] in both cases
			Check(code, 1, missing);
			break;
		case Head: {
			// Check the input and each result of the original six loads.
			constexpr UInt8 regs[]{1,0,1,2,7,3,5};  // ECX EAX ECX EDX EDI EBX EBP
			Check(code, regs[0], missing);
			for (Handle i = 0; i != 6; ++i) {
				code.Bytes(bytes + i * 3, 3);
				Check(code, regs[i+1], missing);
			}
			break;
		}
		case Count: return;
	}
	code.JumpRelative(site.at + site.length);
}

struct Plan {
	Handle target[Count]{};
	enum class Result { Installed, Refused, WriteFailed, RollbackFailed };

	bool Emit(UInt8* bytes, Handle size, Handle base, Handle seen, Handle missing) {
		if (size < kSize || !OriginalBody()) return false;
		for (Handle i = 0; i < Count; ++i) {
			const auto guard = static_cast<Guard>(i);
			const Handle start = base + i * kSlot;
			CodeWriter code(bytes + i * kSlot, kSlot, start);
			CountCase(code, missing ? missing + i * sizeof(Handle) : 0);
			if (guard == Head) {
				code.Byte(0x5d); code.Byte(0x5b); code.Byte(0x5f);  // pop ebp, ebx, edi
			}
			if (guard == Rotation) code.AddStackPointer(4);  // discard the float argument
			code.JumpRelative(guard == Head ? kFaceFalse : kActorDone);
			target[i] = start + code.Size();
			CountCase(code, seen ? seen + i * sizeof(Handle) : 0);
			Walk(code, guard, start);
			if (code.Overflowed()) return false;
		}
		return true;
	}

	template<class Write>
	Result Apply(Write write) const {
		if (!OriginalBody()) return Result::Refused;
		UInt8 saved[Count][18]{};
		for (Handle i = 0; i < Count; ++i) {
			if (!target[i] || sites[i].length < 5 || sites[i].length > sizeof(saved[i])) return Result::Refused;
		}
		for (Handle i = 0; i < Count; ++i) {
			const auto site = sites[i];
			UInt8 replacement[18]{};
			std::memcpy(saved[i], Original(site.at), site.length);
			CodeWriter code(replacement, site.length, site.at);
			code.JumpRelative(target[i]);
			code.Nop(site.length - 5);
			if (write(site.at, replacement, site.length)) continue;
			bool restored = true;
			while (i) {
				--i;
				if (!write(sites[i].at, saved[i], sites[i].length)) restored = false;
			}
			return restored ? Result::WriteFailed : Result::RollbackFailed;
		}
		return Result::Installed;
	}
};
}  // namespace obng::plugin::tracking
