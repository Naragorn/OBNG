// [Route] WanderNearDelay (plugin/src/WanderNearDelayLogic.h): the rule from the INI and the two patches' bytes.

#include "Check.h"
#include "WanderNearDelayLogic.h"

#include <cstring>

namespace wn = obng::plugin::wander_near_delay;

int main() {
	Section("The rule");
	Check(wn::RuleFromIni(1) == wn::Rule::kOn, "1 on");
	Check(wn::RuleFromIni(0) == wn::Rule::kOff && wn::RuleFromIni(2) == wn::Rule::kOff && wn::RuleFromIni(-1) == wn::Rule::kOff, "anything else off");

	Section("The outdoor jump: jp to the normal delay becomes jmp to the same place");
	{
		const wn::Patch& p = wn::kPatches[0];
		Check(p.address == 0x006395B8 && p.size == 2, "two bytes at 006395B8");
		Check(p.before[0] == 0x7A && p.after[0] == 0xEB && p.before[1] == p.after[1] && p.after[1] == 0x04, "jp +4 -> jmp +4, the target 006395BE kept");
	}
	Section("The indoor jump: jnp to the shared fldz becomes six NOPs");
	{
		const wn::Patch& p = wn::kPatches[1];
		Check(p.address == 0x006396AE && p.size == 6, "six bytes at 006396AE");
		std::uint32_t rel = 0;
		std::memcpy(&rel, p.before + 2, 4);
		Check(p.before[0] == 0x0F && p.before[1] == 0x8B && rel == wn::Rel32(0x006396AE, 6, 0x00638DCD), "the game's jnp to 00638DCD");
		bool nops = true;
		for (std::size_t i = 0; i < p.size; ++i) {
			nops = nops && p.after[i] == 0x90;
		}
		Check(nops, "falls through to the normal delay at 006396B4");
	}
	Check(wn::kPatchCount == 2, "two patches");
	return Failures();
}
