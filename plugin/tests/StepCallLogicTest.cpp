#include "Check.h"
#include "StepCallLogic.h"

#include <initializer_list>

namespace sc = obng::plugin::step_call;

namespace {

sc::Found Call(std::uint32_t target) {
	const std::uint32_t rel = target - (sc::kSite + sc::kSize);
	const std::uint8_t site[sc::kSize] = {0xE8, static_cast<std::uint8_t>(rel), static_cast<std::uint8_t>(rel >> 8), static_cast<std::uint8_t>(rel >> 16),
	                                      static_cast<std::uint8_t>(rel >> 24)};
	return sc::Read(site);
}

}  // namespace

int main() {
	const std::uint8_t games[sc::kSize] = {0xE8, 0x8B, 0xE5, 0xFF, 0xFF};  // read in the EXE
	Check(sc::Read(games).kind == sc::Kind::kGames && sc::Read(games).target == sc::kUpdateStep, "the game's own call");
	for (std::uint32_t target : {0x10002780u, 0x7A3F1000u, 0xF0001000u, 0x0040D801u, 0x00401000u}) {
		const sc::Found found = Call(target);
		Check(found.kind == sc::Kind::kOthers && found.target == target, "another plugin's call, below and above the site");
	}
	const std::uint8_t jump[sc::kSize] = {0xE9, 0x8B, 0xE5, 0xFF, 0xFF};
	Check(sc::Read(jump).kind == sc::Kind::kNotACall, "a jump does not come back: left alone");
	const std::uint8_t pushed[sc::kSize] = {0x68, 0x00, 0xD8, 0x40, 0x00};
	Check(sc::Read(pushed).kind == sc::Kind::kNotACall, "not a call");
	const std::uint8_t clock[sc::kSize] = {0xE8, 0xC0, 0xF8, 0x06, 0x00};  // the update step's call of the clock at 0x0040D8AB, read in the EXE
	Check(sc::Read(clock, 0x0040D8AB, 0x0047D170).kind == sc::Kind::kGames, "another call of the game's, by its own address");
	std::uint8_t written[sc::kSize];
	for (std::uint32_t target : {0x0047D170u, 0x10002780u, 0xF0001000u}) {
		sc::Write(written, 0x0040D8AB, target);
		Check(sc::Read(written, 0x0040D8AB, 0x0047D170).target == target, "a written call goes where it should");
	}
	return Failures();
}
