#pragma once

// [Display] FrameLimit: at most so many frames a second. The main loop waits
// behind the update step 0x0040D800 (StepHooks.h), which ends with Present, so
// all of the next frame comes after the wait: its input, its clock (0x0040D89F)
// and what other plugins do at the loop's top. Oblivion Display Tweaks measures
// the frame there (0x0040F1A3) and sets the game's clock and physics step by
// it: a wait between the two would put the last frame's work into the measure.
// Nothing of the game's is changed: not the clock, not Present, not the device.
// Another limiter or vertical sync may be on as well; the lowest rate counts,
// as this one never waits for a moment that has passed.

#include <cstdint>
#include <cstdlib>

namespace obng::plugin::frame_limit {

constexpr double kLowest = 20.0;  // below it a typing mistake is likelier than a wish
constexpr double kHighest = 1000.0;

enum class Kind : std::uint8_t {
	kOff,       // 0 or nothing
	kLimit,     // framesPerSecond counts
	kNotALimit  // not a number from kLowest to kHighest
};

struct Setting {
	Kind kind = Kind::kOff;
	double framesPerSecond = 0.0;
};

// The key's text: a number, a decimal point allowed (59.94), a comment behind
// it as GetPrivateProfileInt takes one.
inline Setting Parse(const char* text) {
	while (*text == ' ' || *text == '\t') {
		++text;
	}
	if (*text == '\0' || *text == ';') {
		return {};
	}
	char* end = nullptr;
	const double value = std::strtod(text, &end);
	if (end == text || (*end != '\0' && *end != ' ' && *end != '\t' && *end != ';')) {
		return {Kind::kNotALimit, 0.0};
	}
	if (value == 0.0) {
		return {};
	}
	if (!(value >= kLowest && value <= kHighest)) {
		return {Kind::kNotALimit, 0.0};
	}
	return {Kind::kLimit, value};
}

// When the next frame may begin, in the performance counter's ticks. Frames
// begin on a beat of one period. One that comes late begins at once and starts
// the beat anew: no frame is made shorter to catch up.
class Beat {
public:
	explicit Beat(std::int64_t period = 0) : period_(period) {}

	// The tick this frame begins at: `now` itself or a later one, at most a
	// period away.
	std::int64_t Begin(std::int64_t now) {
		const std::int64_t begin = started_ && now < next_ ? next_ : now;
		started_ = true;
		next_ = begin + period_;
		return begin;
	}

	// The beat is given up, as after a stretch without a limit.
	void Reset() { started_ = false; }

private:
	std::int64_t period_ = 0;
	std::int64_t next_ = 0;
	bool started_ = false;
};

inline std::int64_t Period(std::int64_t ticksPerSecond, double framesPerSecond) {
	return static_cast<std::int64_t>(static_cast<double>(ticksPerSecond) / framesPerSecond);
}

// How long to sleep, in ticks, when `remaining` are left: a timer wakes late
// by up to `margin`, so the last stretch is waited out awake. 0 = no sleep.
constexpr std::int64_t SleepTicks(std::int64_t remaining, std::int64_t margin) {
	return remaining > margin ? remaining - margin : 0;
}

}  // namespace obng::plugin::frame_limit
