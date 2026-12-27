// Every flow of the water reflection's rest (src/engine/render/WaterReflectionRestLogic.h).

#include "Check.h"
#include "engine/render/WaterReflectionRestLogic.h"

#include <cmath>
#include <limits>

using namespace obng::engine::render::water_reflection_rest;

namespace {
Camera Yaw(float degrees, float x = 0.0f) {
	const float a = degrees * 3.14159265f / 180.0f;
	Camera c;
	c.rotation[0] = std::cos(a), c.rotation[1] = -std::sin(a);
	c.rotation[3] = std::sin(a), c.rotation[4] = std::cos(a);
	c.rotation[8] = 1.0f;
	c.place[0] = x;
	return c;
}

// A Rest whose linger has run out, its last frame rendered.
Rest Quiet(const Camera& c) {
	Rest r;
	for (std::uint32_t i = 0; i < kLinger + 1; ++i) { r.Decide(c, 8); }
	while (r.Decide(c, 8) == Why::Rest) {}
	return r;
}
}  // namespace

int main() {
	const Camera still = Yaw(0.0f);

	Section("The camera's limits");
	Check(!Moved(still, still) && !Moved(still, Yaw(1.9f)) && Moved(still, Yaw(2.1f)) && Moved(still, Yaw(-2.1f)), "2 degrees either way");
	Check(!Moved(still, Yaw(0.0f, 99.0f)) && Moved(still, Yaw(0.0f, 101.0f)), "100 units");
	Check(Moved(still, Yaw(180.0f)), "looking back");
	Camera broken = still;
	broken.place[1] = std::numeric_limits<float>::quiet_NaN();
	Check(Moved(still, broken), "not a number: moved");

	Section("Off, or the first frame: as the game");
	{
		Rest r;
		Check(r.Decide(still, 1) == Why::First && r.Decide(still, 0) == Why::First, "every 1 or 0: always rendered");
		Rest s;
		Check(s.Decide(still, 8) == Why::First && s.Decide(still, 8) == Why::Water, "the first frame, then the linger");
	}

	Section("No water: one frame in 8 after the linger");
	{
		Rest r = Quiet(still);
		for (int i = 0; i < 7; ++i) { Check(r.Decide(still, 8) == Why::Rest, "left out"); }
		Check(r.Decide(still, 8) == Why::Turn && r.Decide(still, 8) == Why::Rest, "its turn, then rest again");
	}

	Section("The camera turns: at once");
	{
		Rest r = Quiet(still);
		Check(r.Decide(Yaw(1.5f), 8) == Why::Rest && r.Decide(Yaw(3.0f), 8) == Why::Camera, "past 2 degrees since the last render");
		Check(r.Decide(Yaw(4.5f), 8) == Why::Rest && r.Decide(Yaw(5.5f), 8) == Why::Camera, "measured from the last render, not the last frame");
	}

	Section("Water seen: every frame for the linger, then rest");
	{
		Rest r = Quiet(still);
		r.WaterSeen();
		Check(r.Decide(still, 8) == Why::Water, "the frame after the pixel");
		for (std::uint32_t i = 1; i < kLinger; ++i) { Check(r.Decide(still, 8) == Why::Water, "within the linger"); }
		Check(r.Decide(still, 8) == Why::Rest, "the linger over");
	}

	Section("The questions: answered in the order asked, none without a place");
	{
		Questions q;
		Check(q.Oldest() == Questions::kNone && q.Next() == 0, "none out");
		for (std::uint32_t i = 0; i < Questions::kRoom; ++i) {
			Check(q.Next() == i, "one place each");
			q.Asked();
		}
		Check(q.Next() == Questions::kNone && q.Oldest() == 0, "all out");
		q.Answered();
		Check(q.Next() == 0 && q.Oldest() == 1, "the first place is free again");
		q.Asked();
		for (std::uint32_t i = 1; i <= Questions::kRoom; ++i) {
			Check(q.Oldest() == i % Questions::kRoom, "round the ring");
			q.Answered();
		}
		Check(q.Oldest() == Questions::kNone && q.Next() == 1, "all answered");
	}
	return Failures();
}
