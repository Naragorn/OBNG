#pragma once
// The depth bias an earlier pass left on the device, taken back before the game's multi-pass shaders that set none of
// their own draw (the plugin's Lighting30Depth.cpp; knowledge/lighting-passes.md, "The depth bias left over").
//
// Read 2026-12-31 in Oblivion.exe 1.2.0.416:
// - Two functions write D3DRS_SLOPESCALEDEPTHBIAS (0xAF) and D3DRS_DEPTHBIAS (0xC3), the only two in the EXE that push
//   those state numbers for a render state (0x0085888F pushes 0xC3 as a pass id): ShadowLightShader's setup 0x007C9F30
//   (0x007CB57A .. 0x007CB647) and Lighting30Shader's 0x007FF4A0 (0x007FFFCC .. 0x00800093). Both write them for every
//   pass they set up: 0 and 0; 0 and -0.0001 (0x00A906F4) for the actor shadow passes 0x177 .. 0x17A and 0x14E .. 0x151;
//   and for a property with the flag 0x80000 1 with -0.0005 (0x00A906F8) in the first, +0.0005 (0x00A77830) in the
//   second. The save argument is 0: nothing puts the old value back after the pass.
// - ParallaxShader's setup 0x008067F0, SkinShader's 0x008098E0 and SpeedTreeBranchShader's 0x0080F280 write neither for
//   the passes they set up themselves, and hand the others (the shadow and fog passes among them) to 0x007C9F30. Their
//   own passes draw with the bias of whatever was drawn before.
// - Those passes come in several: the first writes the depth, the later ones (more lights, the texture, the highlights)
//   add to the picture with the depth test EQUAL. A bias that changes between them fails the test, and the pass is missing.
//
// Derived: the game's own frame has ShadowLightShader passes all along the pass ids, and each puts the bias back to 0.
// [Probe] Lighting30Kinds takes nearly all of them away, so an actor shadow's -0.0001 stays into the next frame until one
// of the few that are left comes by - between two passes of the same wall, or not, as the view has it.
//
// The two sources for each address: the vtable slot (the class by its Complete Object Locator, knowledge/
// culling-and-draw-setup.md) and the function it leads to; the render state's table from the device call in its own
// setter 0x0077B000 ([this + 8 * state + 0x120], then slot 0xE4 of the device) and from Lighting30Shader's calls of it
// (0x007FB51F: [shader + 0x18], slot 0x64).
//
// 64-bit clean: plain values.

#include <cstdint>

namespace obng::engine::render::lighting30_depth {

struct SetupSlot {
	std::uint32_t slot;   // the class's vtable + 0x2C
	std::uint32_t setup;  // the game's function there, thiscall with seven arguments
	const char* shader;
};

inline constexpr SetupSlot kSetups[] = {
    {0x00A9405C + 0x2C, 0x008067F0, "ParallaxShader"},
    {0x00A941AC + 0x2C, 0x008098E0, "SkinShader"},
    {0x00A9459C + 0x2C, 0x0080F280, "SpeedTreeBranchShader"},
};
inline constexpr int kShaders = sizeof(kSetups) / sizeof(kSetups[0]);

inline constexpr std::uint32_t kRenderStateOfShader = 0x18;   // the shader's NiD3DRenderState
inline constexpr std::uint32_t kStateValues = 0x120;          // there: the value on the device by state, eight bytes each
inline constexpr std::uint32_t kSetRenderStateSlot = 0x64;    // its vtable: thiscall (state, value, save)
inline constexpr std::uint32_t kSlopeBias = 0xAF, kDepthBias = 0xC3;
inline constexpr std::uint32_t kCurrentPass = 0x00B42E90;     // dword: the pass id being set up

constexpr std::uint32_t ValueOffset(std::uint32_t state) {
	return kStateValues + 8 * state;
}

// [Probe] Lighting30DepthReset: 0 as the game draws, 1 the bias taken back, 2 counted only (the comparison).
enum class Mode { kOff, kReset, kCount };

constexpr int Shipped() {
	return 1;
}

constexpr Mode ModeOf(int ini, bool kindsOn) {
	return !kindsOn || ini <= 0 ? Mode::kOff : ini == 2 ? Mode::kCount : Mode::kReset;
}

// The actor shadow passes ShadowLightShader's setup makes for these shaders too, with a bias of their own: left alone,
// or the device would be told 0 and -0.0001 again for each of them.
constexpr bool HasItsOwn(std::uint32_t pass) {
	return pass >= 0x177 && pass <= 0x17A;
}

constexpr bool LeftOver(std::uint32_t pass, std::uint32_t slope, std::uint32_t depth) {
	return !HasItsOwn(pass) && (slope != 0 || depth != 0);
}

struct Counts {
	std::uint64_t setups = 0, leftOver = 0;
	std::uint64_t changed = 0;  // setups that found another bias than the shader's setup before: 0 and not 0 in turn
	std::uint32_t lastSlope = 0, lastDepth = 0;  // the last one found that was not 0, the bits of a float
	bool wasLeftOver = false;
};

constexpr void Count(Counts& counts, std::uint32_t pass, std::uint32_t slope, std::uint32_t depth) {
	if (HasItsOwn(pass)) {
		return;
	}
	const bool left = LeftOver(pass, slope, depth);
	counts.changed += counts.setups != 0 && left != counts.wasLeftOver ? 1u : 0u;
	counts.wasLeftOver = left;
	++counts.setups;
	if (left) {
		++counts.leftOver;
		counts.lastSlope = slope;
		counts.lastDepth = depth;
	}
}

}  // namespace obng::engine::render::lighting30_depth
