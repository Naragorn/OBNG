#include "WanderNearDelay.h"

#include <windows.h>

#include "Memory.h"
#include "WanderNearDelayLogic.h"

namespace obng::plugin {

namespace wn = obng::plugin::wander_near_delay;

void InstallWanderNearDelay(const char* iniPath, LogFn log) {
	static bool installed = false;
	const wn::Rule rule = iniPath != nullptr ? wn::RuleFromIni(static_cast<int>(GetPrivateProfileIntA("Route", "WanderNearDelay", 0, iniPath))) : wn::Rule::kOff;
	if (installed || rule == wn::Rule::kOff) {
		return;
	}
	for (const wn::Patch& p : wn::kPatches) {  // both or none: the two branches stay alike
		if (!Verify(p.address, p.before, p.size)) {
			char bytes[48];
			DescribeBytes(p.address, bytes, sizeof(bytes));
			log("Route wander near delay: the %s jump at %08X reads %s, not the game's own bytes; the wander stays as it is", p.name, p.address, bytes);
			return;
		}
	}
	for (const wn::Patch& p : wn::kPatches) {
		if (!SafeWrite(p.address, p.after, p.size)) {
			log("Route wander near delay: the %s jump at %08X could not be written", p.name, p.address);
			return;
		}
	}
	installed = true;
	log("Route wander near delay: on - an actor within 50 units of its wander point waits the normal delay (jumps at %08X and %08X)",
	    wn::kPatches[0].address, wn::kPatches[1].address);
}

}  // namespace obng::plugin
