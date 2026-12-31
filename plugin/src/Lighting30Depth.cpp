#include "Lighting30Depth.h"

#include <windows.h>

#include <cstdint>
#include <cstring>

#include "Memory.h"
#include "engine/render/Lighting30DepthLogic.h"

namespace obng::plugin {

namespace {

namespace depth = obng::engine::render::lighting30_depth;

using SetupFn = UInt32(__thiscall*)(UInt32 shader, UInt32 geometry, UInt32 skin, UInt32 buffer, UInt32 state, UInt32 effects, UInt32 world,
                                    UInt32 bound);
using SetRenderStateFn = void(__thiscall*)(UInt32 renderState, UInt32 state, UInt32 value, UInt32 save);

LogFn g_log = nullptr;
depth::Mode g_mode = depth::Mode::kOff;
bool g_taken[depth::kShaders] = {};
depth::Counts g_counts[depth::kShaders];  // the render thread alone

template <typename T>
T At(UInt32 base, std::uint32_t offset) {
	T value;
	std::memcpy(&value, reinterpret_cast<const void*>(static_cast<std::uintptr_t>(base) + offset), sizeof(T));
	return value;
}

void TakeBiasBack(int which, UInt32 shader) {
	const UInt32 renderState = At<UInt32>(shader, depth::kRenderStateOfShader);
	if (renderState == 0) {
		return;
	}
	const UInt32 pass = At<UInt32>(depth::kCurrentPass, 0);
	const UInt32 slope = At<UInt32>(renderState, depth::ValueOffset(depth::kSlopeBias));
	const UInt32 bias = At<UInt32>(renderState, depth::ValueOffset(depth::kDepthBias));
	depth::Count(g_counts[which], pass, slope, bias);
	if (g_mode != depth::Mode::kReset || !depth::LeftOver(pass, slope, bias)) {
		return;
	}
	const auto set = reinterpret_cast<SetRenderStateFn>(
	    static_cast<std::uintptr_t>(At<UInt32>(At<UInt32>(renderState, 0), depth::kSetRenderStateSlot)));
	set(renderState, depth::kSlopeBias, 0, 0);
	set(renderState, depth::kDepthBias, 0, 0);
}

// In the setup slot of each shader: the bias first, then the game's setup.
template <int kWhich>
UInt32 __fastcall Setup(UInt32 shader, void*, UInt32 geometry, UInt32 skin, UInt32 buffer, UInt32 state, UInt32 effects, UInt32 world, UInt32 bound) {
	TakeBiasBack(kWhich, shader);
	const auto game = reinterpret_cast<SetupFn>(static_cast<std::uintptr_t>(depth::kSetups[kWhich].setup));
	return game(shader, geometry, skin, buffer, state, effects, world, bound);
}

template <int kWhich>
bool Take() {
	const UInt32 theirs = depth::kSetups[kWhich].setup;
	const UInt32 ours = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&Setup<kWhich>));
	UInt8 expected[4];
	std::memcpy(expected, &theirs, sizeof(expected));
	g_taken[kWhich] = Verify(depth::kSetups[kWhich].slot, expected, sizeof(expected)) && SafeWrite(depth::kSetups[kWhich].slot, &ours, sizeof(ours));
	return g_taken[kWhich];
}

}  // namespace

void InstallLighting30Depth(const char* iniPath, LogFn log, bool kindsOn) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	g_mode = depth::ModeOf(static_cast<int>(GetPrivateProfileIntA("Probe", "Lighting30DepthReset", depth::Shipped(), iniPath)), kindsOn);
	if (g_mode == depth::Mode::kOff) {
		return;
	}
	g_log = log;
	static_assert(depth::kShaders == 3, "a Take for every shader");
	Take<0>();
	Take<1>();
	Take<2>();
	for (int i = 0; i < depth::kShaders; ++i) {
		if (!g_taken[i]) {
			log("Probe: Lighting30 depth reset - %s's setup slot at %08X is not the game's own or could not be written; its passes keep "
			    "the depth bias left by the pass before",
			    depth::kSetups[i].shader, depth::kSetups[i].slot);
		}
	}
	log("Probe: Lighting30 depth reset - %s: the depth bias an actor shadow leaves behind is %s before ParallaxShader, SkinShader and "
	    "SpeedTreeBranchShader set up a pass of their own",
	    g_mode == depth::Mode::kReset ? "on" : "counting only", g_mode == depth::Mode::kReset ? "put back to 0" : "counted and left");
}

void LogLighting30DepthSummary() {
	if (g_mode == depth::Mode::kOff) {
		return;
	}
	for (int i = 0; i < depth::kShaders; ++i) {
		const depth::Counts& c = g_counts[i];
		if (!g_taken[i] || c.setups == 0) {
			continue;
		}
		float slope, bias;
		std::memcpy(&slope, &c.lastSlope, sizeof(slope));
		std::memcpy(&bias, &c.lastDepth, sizeof(bias));
		g_log("Probe: Lighting30 depth reset (%s) - %s since the start: %llu setups, %llu found a depth bias left over (the last: slope %g, bias %g), "
		      "%llu found it different from the setup before",
		      g_mode == depth::Mode::kReset ? "on" : "counting only", depth::kSetups[i].shader, c.setups, c.leftOver, static_cast<double>(slope),
		      static_cast<double>(bias), c.changed);
	}
}

}  // namespace obng::plugin
