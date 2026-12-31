#include "Check.h"
#include "FrameLimitLogic.h"

#include <initializer_list>

namespace fl = obng::plugin::frame_limit;

namespace {

bool Limits(const char* text, double wanted) {
	const fl::Setting setting = fl::Parse(text);
	return setting.kind == fl::Kind::kLimit && setting.framesPerSecond == wanted;
}

void TheSetting() {
	for (const char* off : {"", " ", "0", "0.0", "; 60", "0 ; no limit"}) {
		Check(fl::Parse(off).kind == fl::Kind::kOff, "off");
	}
	Check(Limits("60", 60.0) && Limits(" 120", 120.0) && Limits("59.94", 59.94), "a number");
	Check(Limits("60 ; my screen", 60.0) && Limits("60;my screen", 60.0) && Limits("60\t; tab", 60.0), "a comment behind it");
	Check(Limits("20", 20.0) && Limits("1000", 1000.0), "the ends of the range");
	for (const char* wrong : {"6", "19.9", "1001", "-60", "59,94", "60fps", "on", "nan", "inf", "1e9"}) {
		Check(fl::Parse(wrong).kind == fl::Kind::kNotALimit, "not a limit");
	}
}

void TheBeat() {
	fl::Beat beat(100);
	Check(beat.Begin(1000) == 1000, "the first frame begins at once");
	Check(beat.Begin(1030) == 1100, "an early one waits for the beat");
	Check(beat.Begin(1100) == 1200, "the wait's end is the next one's start, whatever the last step took");
	Check(beat.Begin(1207) == 1300, "a late wake-up does not move the beat");
	Check(beat.Begin(1300 + 100) == 1400, "on the beat: no wait");
	Check(beat.Begin(1530) == 1530, "a late one begins at once");
	Check(beat.Begin(1540) == 1630, "and the beat goes on from there, not from the missed one");
	Check(beat.Begin(90000) == 90000 && beat.Begin(90001) == 90100, "a long load leaves no debt");
	beat.Reset();
	Check(beat.Begin(90101) == 90101, "after a reset no wait for the old beat");
}

void TheWait() {
	Check(fl::Period(10'000'000, 60.0) == 166'666, "a sixtieth");
	Check(fl::Period(10'000'000, 1000.0) == 10'000, "the shortest");
	Check(fl::SleepTicks(150, 10) == 140, "the margin is waited out awake");
	Check(fl::SleepTicks(10, 10) == 0 && fl::SleepTicks(0, 10) == 0, "too short for the timer");
}

}  // namespace

int main() {
	TheSetting();
	TheBeat();
	TheWait();
	return Failures();
}
