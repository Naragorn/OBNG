#include "Check.h"
#include "FrameClockLogic.h"

#include <cmath>
#include <cstring>
#include <initializer_list>

namespace fc = obng::plugin::frame_clock;
namespace up = obng::engine::time::update;
using obng::engine::time::TimeInfo;

namespace {

constexpr std::int64_t kHz = 10'000'000;

// What GetTickCount says at `ms`: Windows moves it every 15.625 ms, Wine every one.
std::uint32_t TickAt(double ms, double step, std::uint32_t boot) {
	return boot + static_cast<std::uint32_t>(std::floor(std::floor(ms / step) * step));
}

struct Played {
	double realMs = 0.0, givenMs = 0.0, engineMs = 0.0;
	double worstFrame = 0.0;      // given against the frame's length
	double worstTickStep = 0.0;   // the handed tick's step against it, after the first second
	std::uint32_t mostLead = 0;
	bool back = false, behind = false;
};

// Frames of `frameMs` against a tick of `step`, the counter `drift` off the tick's time.
Played Play(double frameMs, double step, std::uint32_t boot, double drift, int frames) {
	Played p;
	fc::Tick clock;
	double ms = 7.3;
	std::uint32_t lastTick = 0, lastHanded = 0;
	std::int64_t lastCounter = 0;
	for (int i = 0; i < frames; ++i, ms += frameMs) {
		const std::uint32_t tick = TickAt(ms, step, boot);
		const auto counter = static_cast<std::int64_t>(ms * (1.0 + drift) * 10'000.0) + 123'456'789'000;
		const std::uint32_t handed = clock.Next(tick, counter, kHz);
		p.behind |= static_cast<std::int32_t>(handed - tick) < 0;
		p.mostLead = handed - tick > p.mostLead ? handed - tick : p.mostLead;
		if (i != 0) {
			p.back |= static_cast<std::int32_t>(handed - lastHanded) < 0;
			const double given = fc::Milliseconds(counter - lastCounter, kHz);
			p.realMs += frameMs;
			p.givenMs += given;
			p.engineMs += up::FrameMs(tick - lastTick);
			p.worstFrame = std::fmax(p.worstFrame, std::fabs(given - frameMs));
			if (ms > 1000.0) {
				p.worstTickStep = std::fmax(p.worstTickStep, std::fabs(static_cast<double>(handed - lastHanded) - frameMs));
			}
		}
		lastTick = tick;
		lastHanded = handed;
		lastCounter = counter;
	}
	return p;
}

void TestClock() {
	Section("The clock against Windows' tick of 15.625 ms and a tick of 1 ms");
	for (const double step : {15.625, 1.0}) {
		for (const double fps : {30.0, 60.0, 75.0, 90.0, 120.0, 144.0, 240.0, 500.0}) {
			const double frame = 1000.0 / fps;
			const Played p = Play(frame, step, 4'294'960'000u, 0.0, 20'000);  // the tick wraps on the way
			char what[160];
			std::snprintf(what, sizeof(what), "%.3f ms tick, %.0f fps: the game runs %.3f x as fast by its own clock, %.4f x by this one", step, fps,
			              p.engineMs / p.realMs, p.givenMs / p.realMs);
			Check(std::fabs(p.givenMs / p.realMs - 1.0) < 1e-4 && p.worstFrame < 0.001, what);
			Check(!p.back && !p.behind && p.mostLead <= fc::kMostLeadMs, "the handed tick never goes back, never behind GetTickCount, never far ahead");
			Check(p.worstTickStep < 1.001, "and steps by the frame's length, to the whole millisecond");
		}
	}
	Section("A counter that drifts against the tick");
	for (const double drift : {2e-4, -2e-4}) {
		const Played p = Play(1000.0 / 60.0, 15.625, 1'000u, drift, 60 * 3600);  // an hour
		Check(!p.back && !p.behind && p.mostLead <= fc::kMostLeadMs, "an hour later the two are still together");
	}
}

void TestTick() {
	Section("The handed tick's corners");
	fc::Tick t;
	Check(t.Next(5000, 0, 0) == 5000, "no counter: the game's tick");
	Check(t.Next(5000, 1'000'000, kHz) == 5000, "the first one is the game's");
	Check(t.Next(5000, 1'050'000, kHz) == 5005, "the tick stands, the time goes on");
	Check(t.Next(5000, 1'900'000, kHz) == 5020, "a tick that stays behind holds it at 20 ms");
	Check(t.Next(5000, 1'905'000, kHz) == 5020, "and it waits there");
	Check(t.Next(5016, 1'910'000, kHz) >= 5020, "not back when the tick moves on");
	Check(t.Next(9000, 2'000'000, kHz) == 9000, "a tick far ahead (a stop of the program) is followed at once");
	Check(t.Next(100, 2'100'000, kHz) == 120, "a tick from another clock, far back, is followed too");
}

void TestSeconds() {
	Section("The frame's seconds");
	Check(std::fabs(fc::Milliseconds(133'333, kHz) - 13.3333) < 1e-9, "13.3333 ms stays 13.3333");
	Check(fc::Milliseconds(2'000, kHz) == 1.0 && fc::Milliseconds(0, kHz) == 1.0 && fc::Milliseconds(-5, kHz) == 1.0 && fc::Milliseconds(5, 0) == 1.0,
	      "at least 1 ms, as the update has it");
	Check(fc::Milliseconds(1'666'000, kHz) == 166.6 && fc::Milliseconds(1'667'000, kHz) == 166.0 && fc::Milliseconds(90'000'000, kHz) == 166.0,
	      "above 166.67 ms 166, as the update has it");
	TimeInfo info{};
	Check(fc::Applies(info, true) && !fc::Applies(info, false), "from the second frame on");
	info.fixedStepMs = 16.6667f;
	Check(!fc::Applies(info, true), "a fixed step stays");
	info.fixedStepMs = 0.0f;
	info.freezeDepth = 1;
	Check(!fc::Applies(info, true), "a frozen clock stays at 0");
}

void TestTrace() {
	Section("The trace's line");
	fc::Trace trace;
	char line[900];
	std::uint32_t tick = 100;
	trace.Add(tick, 0.0, 0.0f);  // only the first tick
	for (int i = 0; i < 100; ++i) {
		tick += i % 4 == 0 ? 32 : 16;
		trace.Add(tick, 20.0, 0.020f);
	}
	trace.Line(line, sizeof(line));
	Check(std::strcmp(line, "100 frames in 2000 ms; GetTickCount made them 2000 ms, 6.00 ms off a frame (16 ms: 75, 32 ms: 25, the rest rarer); "
	                        "the game was given 2000 ms, 0.00 ms off a frame") == 0,
	      line);
	trace.Clear();
	Check(trace.RealMs() == 0.0, "cleared");
	trace.Add(tick + 7, 7.0, 0.007f);
	trace.Line(line, sizeof(line));
	Check(std::strstr(line, "1 frames in 7 ms; GetTickCount made them 7 ms") == line, "and goes on from the last tick");
	fc::Trace full;
	std::uint32_t at = 0;
	for (std::uint32_t i = 0; i < 52; ++i) {
		full.Add(at += i, 4'000'000.0, 0.1f);
	}
	full.Line(line, sizeof(line));
	Check(std::strlen(line) < sizeof(line), "a long line fits");
}

}  // namespace

int main() {
	TestClock();
	TestTick();
	TestSeconds();
	TestTrace();
	return Failures();
}
