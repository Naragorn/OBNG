// Every flow of the depth bias taken back (src/engine/render/Lighting30DepthLogic.h): the key, the slots, the passes that
// bring a bias of their own, what counts as left over, the counts.

#include "Check.h"
#include "engine/render/Lighting30DepthLogic.h"

using namespace obng::engine::render::lighting30_depth;
using namespace obng::test;

int main() {
	constexpr std::uint32_t kShadowBias = 0xB8D1B717;  // -0.0001f
	constexpr std::uint32_t kOne = 0x3F800000, kPulled = 0xBA03126F;  // 1.0f, -0.0005f

	Section("The key");
	Check(ModeOf(1, true) == Mode::kReset && ModeOf(Shipped(), true) == Mode::kReset, "on as shipped");
	Check(ModeOf(2, true) == Mode::kCount, "2 counts only");
	Check(ModeOf(3, true) == Mode::kReset, "any other number: on");
	Check(ModeOf(0, true) == Mode::kOff && ModeOf(-1, true) == Mode::kOff, "0 and below: off");
	Check(ModeOf(1, false) == Mode::kOff && ModeOf(2, false) == Mode::kOff, "off without Lighting30Kinds");

	Section("The slots and the render state's table");
	Check(kShaders == 3 && kSetups[0].slot == 0x00A94088 && kSetups[1].slot == 0x00A941D8 && kSetups[2].slot == 0x00A945C8, "the three setup slots");
	Check(ValueOffset(0) == 0x120 && ValueOffset(kSlopeBias) == 0x698 && ValueOffset(kDepthBias) == 0x738, "eight bytes a state from 0x120");

	Section("The passes with a bias of their own");
	Check(!HasItsOwn(0x176) && HasItsOwn(0x177) && HasItsOwn(0x17A) && !HasItsOwn(0x17B), "0x177 .. 0x17A");

	Section("Left over");
	Check(!LeftOver(176, 0, 0), "nothing on the device");
	Check(LeftOver(176, 0, kShadowBias), "an actor shadow's bias");
	Check(LeftOver(269, kOne, kPulled) && LeftOver(269, kOne, 0), "a slope alone counts too");
	Check(!LeftOver(0x177, 0, kShadowBias), "not for the shadow pass itself");

	Section("The counts");
	{
		Counts counts;
		Count(counts, 76, 0, kShadowBias);
		Check(counts.setups == 1 && counts.leftOver == 1 && counts.changed == 0, "the first setup has none before it");
		Count(counts, 234, 0, 0);
		Count(counts, 269, 0, 0);
		Check(counts.setups == 3 && counts.leftOver == 1 && counts.changed == 1, "back to 0 between two passes: one change");
		Count(counts, 0x177, 0, kShadowBias);
		Check(counts.setups == 3 && counts.changed == 1, "a shadow pass is not counted");
		Count(counts, 76, kOne, kPulled);
		Check(counts.leftOver == 2 && counts.changed == 2 && counts.lastSlope == kOne && counts.lastDepth == kPulled, "the last one found");
	}
	return Failures();
}
