// Where and when the grass fade fix writes its two entries of the device's
// method table (plugin/src/GrassFadeInstallLogic.h): on the main thread only,
// once, and only with a device. Until 2026-12-05 a thread of the fix's own
// wrote them as soon as the device appeared, while the main thread was still
// creating it and other modules patched the same page: the startup crash
// "access violation writing ... at OBNG.dll+99A73" (SafeWrite).

#include "Check.h"
#include "GrassFadeInstallLogic.h"

#include <string>

namespace gi = obng::plugin::grass_fade_install;

namespace {

void TestChoose() {
	Section("Where the entries are written");
	Check(gi::ChooseInstall(true, true) == gi::InstallAt::kNow, "the device there at the plugin's load: at once, on the loading (main) thread");
	Check(gi::ChooseInstall(true, false) == gi::InstallAt::kNow, "the device there, the renderer's call taken by another module: still at once");
	Check(gi::ChooseInstall(false, true) == gi::InstallAt::kRendererMade,
	      "no device yet, the game's own call of NiDX9Renderer::Create: right after it returns, on the main thread");
	Check(gi::ChooseInstall(false, false) == gi::InstallAt::kFirstStep,
	      "no device yet and the call not the game's own: before the first update step, on the main thread");
	Check(std::string(gi::InstallAtName(gi::InstallAt::kNow)) != gi::InstallAtName(gi::InstallAt::kRendererMade) &&
	          std::string(gi::InstallAtName(gi::InstallAt::kRendererMade)) != gi::InstallAtName(gi::InstallAt::kFirstStep),
	      "each place has its name for the log");
}

void TestHookNow() {
	Section("Whether to write them now");
	Check(gi::HookNow(false, 0x12345678u), "not yet written and a device: write");
	Check(!gi::HookNow(false, 0u), "no device (the renderer's creation failed, or not made yet): nothing");
	Check(!gi::HookNow(true, 0x12345678u), "written before: never twice (the step hook asks every step)");
	Check(!gi::HookNow(true, 0u), "written before and no device: nothing");
}

}  // namespace

int main() {
	TestChoose();
	TestHookNow();
	return Failures();
}
