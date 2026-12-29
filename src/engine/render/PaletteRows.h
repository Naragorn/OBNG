#pragma once

// Steam 1.2.416. The implementation and call at 0x007C9288 agree on
// (skin, world, transpose, registers, separate). The same instance and
// node fields are used in the skin bound walk 0x0072BB30. OBVR's
// MirrorStampLogic.h identifies the origin writer 0x00762640, matching
// the loads at 0x0076592B..45. See knowledge/bone-palettes.md.
#include "PaletteRowsLogic.h"
#include "engine/diagnostics/ImageSpan.h"
#include "engine/scene/SceneUpdate.h"

namespace obng::engine::render::palette::engine {
namespace su = scene::scene_update::engine;
constexpr Handle kMethod = 0x007655F0, kLoop = 0x007657FA, kFinish = 0x0076596A;
constexpr Handle kOrigin = 0x00B3F92C;
constexpr Handle kCapacity = 0x1C, kMatrices = 0x20, kRegisters = 0x24;
static_assert(kCapacity + 4 == kMatrices && kMatrices + 4 == kRegisters);
static_assert(su::kWorldTransformOffset == 0x64 && su::kSkinBonesOffset == 0x14);
static_assert(su::kSkinBoneCountOffset == 0x40 && su::kSkinBoneDataOffset == 0x44);
static_assert(su::kSkinBoneRecordSize == 0x4C && su::kSkinDataOffset == 8);

inline bool Original() {
	using diagnostics::MatchesImage;
	// Include the compose and both matrix helpers whose arithmetic is
	// replaced, plus the thresholds for the unreachable normalize write.
	return MatchesImage(kMethod,0x00765990,0xcb00edb6u) &&
	       MatchesImage(0x0053D7A0,0x0053D84D,0xf4157ef4u) &&
	       MatchesImage(0x007100A0,0x00710185,0x88adc492u) &&
	       MatchesImage(0x007101F0,0x00710241,0x7faa6366u) &&
	       MatchesImage(0x00A88D38,0x00A88D48,0x7574e3dau);
}

// 0x007655F0 reserves 0xE8 bytes and saves four registers. The temporary
// destination and data slots are repurposed by the loop. Use the skin's
// current arrays both at the entry and after the original has written.
struct Frame {
	Handle locals[7], count, nodes, renderer;
	Handle scratch[52];
	Handle caller, skin, world, transpose, registers, separate;
};
static_assert(offsetof(Frame,count) == 0x1C && offsetof(Frame,nodes) == 0x20);
static_assert(offsetof(Frame,skin) == 0xFC && offsetof(Frame,registers) == 0x108);
static_assert(offsetof(Frame,separate) == 0x10C && sizeof(Frame) == 0x110);

inline bool Span(Handle p, Handle n) {
	return p && !(p & 3) && n && p <= UINT32_MAX - n;
}

struct Port {
	Handle nodes, binds, output;

	static constexpr Handle Registers() { return 3; }
	static constexpr bool Separate() { return true; }

	bool Disjoint(Handle bytes, Handle input, Handle length) const {
		return Span(input,length) && (input + length <= output || output + bytes <= input);
	}

	bool Valid(Handle count) const {
		if (!count || count > UINT32_MAX / su::kSkinBoneRecordSize) return false;
		const Handle bytes = count * sizeof(Matrix);
		if (!Span(output,bytes) || !Disjoint(bytes,binds,count*su::kSkinBoneRecordSize) ||
		    !Disjoint(bytes,nodes,count*sizeof(Handle)) || !Disjoint(bytes,kOrigin,sizeof(Origin))) return false;
		// The output is a separate allocation in 0x007656A4..0x00765700.
		// Check this for modded node data too before allowing a retry.
		for (Handle i = 0; i != count; ++i) {
			const auto node = su::Dword(nodes,4*i);
			if (!Disjoint(bytes,node,su::kWorldTransformOffset+sizeof(Transform))) return false;
		}
		return true;
	}

	const Transform& World(Handle i) const {
		return *static_cast<const Transform*>(su::Pointer(su::Dword(nodes,4*i) + su::kWorldTransformOffset));
	}
	const Transform& Bind(Handle i) const {
		return *static_cast<const Transform*>(su::Pointer(binds + i * su::kSkinBoneRecordSize));
	}
	Matrix& Output(Handle i) const { return static_cast<Matrix*>(su::Pointer(output))[i]; }
};

inline std::uint16_t ControlWord() {
	std::uint16_t word;
#if defined(_MSC_VER) && !defined(__clang__)
	__asm fnstcw word
#else
	asm volatile("fnstcw %0" : "=m"(word));
#endif
	return word;
}

template<bool Shadow>
inline Result Run(const Frame& f) {
	if (!f.count || f.registers != 3 || !(f.separate & 0xFF) || !f.skin) return Result::Unsupported;
	const auto data = su::Dword(f.skin,su::kSkinDataOffset);
	if (!data || su::Dword(f.skin,kCapacity) < f.count || su::Dword(f.skin,kRegisters) != 3 ||
	    su::Dword(data,su::kSkinBoneCountOffset) != f.count || su::Dword(f.skin,su::kSkinBonesOffset) != f.nodes)
		return Result::Unsupported;
	const Port p{f.nodes, su::Dword(data,su::kSkinBoneDataOffset), su::Dword(f.skin,kMatrices)};
	if constexpr (!Shadow) {
		if (p.output != f.locals[4] || data != f.locals[5]) return Result::Unsupported;
	}
	Origin origin;
	std::memcpy(&origin, su::Pointer(kOrigin), sizeof(origin));
	return Build<Shadow>(p, f.count, origin, ControlWord());
}
}  // namespace obng::engine::render::palette::engine
