#pragma once

// [Display] PreciseFrameClock: the main loop's clock without GetTickCount's
// steps (knowledge/frame-clock.md). The loop hands GetTickCount to the time
// info's update, 0x0047D170, once a frame (0x0040D89F, the call 0x0040D8AB).
// Windows moves that tick 64 times a second, so a 16.7 ms frame reads as 15,
// 16 or 32 ms and a 6.9 ms one as 1, 15 or 16: the "64 Hz bug" that Oblivion
// Stutter Remover (bFix64Hertz, now bReplaceGetTickCount) and Oblivion Display
// Tweaks (iTickFix) replace GetTickCount for. Even an exact tick is rounded to
// whole milliseconds.
//
// Here the one call is OBNG's, in two parts, both from the performance counter:
// the tick it hands on moves every millisecond (menus, sounds and faces take
// their times from it), and behind the update the frame's seconds are the
// frame's own length. GetTickCount itself stays as it is for everyone.

#include <cstdint>
#include <cstdio>

#include "engine/time/TimeInfo.h"
#include "engine/time/TimeInfo_UpdateLogic.h"

namespace obng::plugin::frame_clock {

constexpr std::uint32_t kSite = 0x0040D8AB;    // call 0x0047D170, ECX = 0x00B33E90, the tick pushed, EAX not used after it (read)
constexpr std::uint32_t kMostLeadMs = 20;      // GetTickCount is at most one step, 15.6 ms, behind the time

// A tick that moves every millisecond and stays with GetTickCount: never behind
// it, at most kMostLeadMs ahead, so the two may be compared and never drift
// apart. A tick is never ahead of the time, so every one that overtakes this
// clock moves it up, until it runs at the steps' front edge.
class Tick {
public:
	std::uint32_t Next(std::uint32_t tick, std::int64_t counter, std::int64_t frequency) {
		if (frequency <= 0) {
			return tick;
		}
		std::uint32_t now = startTick_ + static_cast<std::uint32_t>((counter - startCounter_) * 1000 / frequency);
		if (!started_ || now - tick > kMostLeadMs) {  // unsigned: behind the tick as well
			now = started_ && static_cast<std::int32_t>(now - tick) > 0 ? tick + kMostLeadMs : tick;
			startTick_ = now;
			startCounter_ = counter;
		}
		if (started_ && last_ - now <= kMostLeadMs) {
			now = last_;  // the lead was cut: the time waits, it never goes back
		}
		started_ = true;
		last_ = now;
		return now;
	}

private:
	std::int64_t startCounter_ = 0;
	std::uint32_t startTick_ = 0;
	std::uint32_t last_ = 0;
	bool started_ = false;
};

// Whether the frame's seconds are replaced: not while the clock is frozen (the
// update writes 0) and not under a fixed step, which iFPSClamp, Display Tweaks'
// bFPSFix and Stutter Remover's bInject_iFPSClamp set.
inline bool Applies(const engine::time::TimeInfo& info, bool havePrevious) {
	return havePrevious && !engine::time::update::IsFrozen(info.freezeDepth) && engine::time::update::IsVariableMode(info.fixedStepMs);
}

// The frame's length, held to the update's own range: 1 to 166.67 ms, 166 above it.
inline double Milliseconds(std::int64_t ticks, std::int64_t frequency) {
	namespace up = engine::time::update;
	const double ms = frequency > 0 ? static_cast<double>(ticks) * 1000.0 / static_cast<double>(frequency) : 0.0;
	if (!(ms > up::kZeroDeltaMs)) {
		return up::kZeroDeltaMs;
	}
	return ms > static_cast<double>(up::kFrameCeilingMs) ? up::kCeilingMs : ms;
}

// [Probe] FrameClockTrace: what GetTickCount made of the frames and what the
// game was given, over a stretch.
class Trace {
public:
	static constexpr unsigned kTop = 50;  // whole milliseconds up to here are counted each

	void Add(std::uint32_t tick, double realMs, float givenSeconds) {
		if (haveTick_) {
			const std::uint32_t read = engine::time::update::FrameMs(tick - lastTick_);
			++counts_[read < kTop ? read : kTop];
			++frames_;
			readMs_ += read;
			realMs_ += realMs;
			const double given = givenSeconds * 1000.0;
			givenMs_ += given;
			const double off = given > realMs ? given - realMs : realMs - given;
			offMs_ += off;
			const double readOff = read > realMs ? read - realMs : realMs - read;
			readOffMs_ += readOff;
		}
		lastTick_ = tick;
		haveTick_ = true;
	}

	double RealMs() const { return realMs_; }

	void Line(char* out, unsigned size) const {
		int used = std::snprintf(out, size, "%u frames in %.0f ms; GetTickCount made them %.0f ms, %.2f ms off a frame (", frames_, realMs_, readMs_,
		                         frames_ != 0 ? readOffMs_ / frames_ : 0.0);
		for (unsigned i = 0; i <= kTop && used > 0 && static_cast<unsigned>(used) + 24 < size; ++i) {
			if (counts_[i] != 0 && counts_[i] * 200 >= frames_) {  // from half a percent
				used += std::snprintf(out + used, size - static_cast<unsigned>(used), "%u%s ms: %u, ", i, i == kTop ? "+" : "", counts_[i]);
			}
		}
		if (used > 0 && static_cast<unsigned>(used) + 72 < size) {
			std::snprintf(out + used, size - static_cast<unsigned>(used), "the rest rarer); the game was given %.0f ms, %.2f ms off a frame", givenMs_,
			              frames_ != 0 ? offMs_ / frames_ : 0.0);
		}
	}

	void Clear() {
		const std::uint32_t tick = lastTick_;
		*this = Trace{};
		lastTick_ = tick;
		haveTick_ = true;
	}

private:
	unsigned counts_[kTop + 1] = {};
	unsigned frames_ = 0;
	double readMs_ = 0.0, realMs_ = 0.0, givenMs_ = 0.0, offMs_ = 0.0, readOffMs_ = 0.0;
	std::uint32_t lastTick_ = 0;
	bool haveTick_ = false;
};

}  // namespace obng::plugin::frame_clock
