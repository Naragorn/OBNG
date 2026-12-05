#pragma once

// Where and when the grass fade fix (GrassFadeFix.cpp) writes its two entries
// of the device's method table. Always on the main thread, once, and only with
// a device.
//
// Until 2026-12-05 a thread of the fix's own polled the renderer every 250 ms
// and wrote the entries as soon as [0x00B3F928]+0x280 held a device - while
// the main thread was still inside the renderer's creation, where OBVR (its
// CreateDevice hook) and DXVK write entries on the same page of D3D9.DLL's
// table. SafeWrite opens the page, writes and puts the old protection back;
// with two writers, one put the page back to read-only while the other was
// writing: "access violation writing 5775E9BC (D3D9.DLL+69E9BC) at
// OBNG.dll+99A73" (SafeWrite + 0xA3, called from the poller), Windows,
// 20261205-120442 and -210424, about 2 in 25 game starts (OBVR's crash report,
// OBNG.map of a158787's build).
//
// The fix's hooks act when a shader is bound (SetVertexShader makes the twin)
// and when one is created at a released one's address (CreateVertexShader
// forgets it), so they need not be in before the game's shaders are created,
// only before anything is drawn - any main-thread point after the device
// exists will do. The nearest is the return of NiDX9Renderer::Create
// (0x0076BD40) in the game's renderer setup (0x00498340, the call at
// 0x00498519), which runs on the main thread after the plugins are loaded.

#include <cstdint>

namespace obng::plugin::grass_fade_install {

enum class InstallAt : std::uint8_t {
	kNow,           // the device is there at the plugin's load: the loading thread is the main thread
	kRendererMade,  // right after the game's call of NiDX9Renderer::Create returns
	kFirstStep,     // before the first update step (StepHooks.h), when the call is not the game's own
};

// `deviceThere`: [0x00B3F928]+0x280 holds a device at the plugin's load;
// `rendererCallIsTheGames`: 0x00498519 still holds the game's call.
constexpr InstallAt ChooseInstall(bool deviceThere, bool rendererCallIsTheGames) {
	return deviceThere ? InstallAt::kNow : rendererCallIsTheGames ? InstallAt::kRendererMade : InstallAt::kFirstStep;
}

constexpr const char* InstallAtName(InstallAt at) {
	return at == InstallAt::kNow ? "at the plugin's load"
	       : at == InstallAt::kRendererMade ? "as the game's renderer is made"
	                                        : "before the first update step";
}

// Whether to write the entries now: not before, and with a device.
constexpr bool HookNow(bool hooked, std::uint32_t device) { return !hooked && device != 0; }

}  // namespace obng::plugin::grass_fade_install
