// The second eye's switch through a twin (plugin/src/StereoTwinSwitch.h):
// every path a switch takes in every mode, the device calls each makes and
// their order, what the first eye gets back, the counters, and the check -
// with the eye switch and the device as recording fakes.

#include "Check.h"
#include "StereoTwinSwitch.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace st = obng::plugin::stereo_twin;
namespace eye = obng::plugin::stereo_eye_switch;

namespace {

std::string g_log;

struct FakePort {
	void ReadView(float out[16]) const {
		for (int i = 0; i < 16; ++i) {
			out[i] = i % 5 == 0 ? 1.0f : 0.0f;  // the identity: right = x, up = y, direction = z
		}
		g_log += "view;";
	}
	void SetViewport(const eye::Viewport& v) const { g_log += v.x == 0 ? "vp0;" : "vp1;"; }
};

struct FakeInner {
	FakePort* port;
	const eye::EyeData* eyes = nullptr;
	bool viewportOnly = false;
	bool carried = false;
	eye::RegisterPairs* pairs = nullptr;
	void Switch(std::uint8_t e) { g_log += e == 1 ? "inner1;" : "inner0;"; }
};

struct FakeDevice {
	std::uint32_t bound = 5;
	st::TwinInfo info{9, 0};
	std::uint32_t Bound() {
		g_log += "bound;";
		return bound;
	}
	st::TwinInfo Twin(std::uint32_t program, bool copy) {
		char line[32];
		std::snprintf(line, sizeof(line), "twin(%u,%d);", program, copy ? 1 : 0);
		g_log += line;
		return info;
	}
	void Bind(std::uint32_t program) {
		bound = program;
		g_log += "bind(" + std::to_string(program) + ");";
	}
	void EnterSecondEye(const float d[4]) {
		char line[64];
		std::snprintf(line, sizeof(line), "eye(%.4f,%.4f,%.4f,%.4f);", static_cast<double>(d[0]), static_cast<double>(d[1]), static_cast<double>(d[2]),
		              static_cast<double>(d[3]));
		g_log += line;
	}
	void LeaveSecondEye() { g_log += "leave;"; }
	void Projection(float out[16]) {
		for (int i = 0; i < 16; ++i) {
			out[i] = i % 5 == 0 ? 2.0f : 0.0f;  // P00 = P11 = P22 = P33 = 2
		}
		g_log += "proj;";
	}
};

struct Rig {
	FakePort port;
	FakeDevice device;
	eye::EyeData eyes{};
	eye::RegisterPairs pairs;
	FakeInner inner{&port};
	st::Counters counters;
	st::TwinSwitch<FakeInner, FakeDevice> twin{&inner, &device};

	explicit Rig(st::Mode mode) {
		eyes.secondEyeOffset = eye::Vec3{0.0625f, 0.0f, 0.0f};
		eyes.viewport[0].x = 0;
		eyes.viewport[1].x = 1000;
		inner.eyes = &eyes;
		inner.pairs = &pairs;
		twin.mode = mode;
		twin.counters = &counters;
	}
	std::string Round() {
		g_log.clear();
		twin.Switch(1);
		g_log += "|";
		twin.Switch(0);
		return g_log;
	}
};

void TestOffAndToday() {
	Section("Off, and today's way with its reasons");
	Rig off(st::Mode::kOff);
	Check(off.Round() == "inner1;|inner0;", "off: the eye switch alone, no device call");
	Rig on(st::Mode::kOn);
	on.device.info = st::TwinInfo{};
	Check(on.Round() == "bound;twin(5,0);inner1;|inner0;" && on.counters.today == 1 && on.counters.noTwin == 1,
	      "on, a program without a twin: asked, then today's switch");
	on.device.bound = 0;
	Check(on.Round() == "bound;inner1;|inner0;" && on.counters.noProgram == 1, "on, no program bound (fixed function): not asked for a twin");
	on.inner.viewportOnly = true;
	Check(on.Round() == "inner1;|inner0;" && on.counters.follower == 1, "on, a camera follower: today's viewport-only switch, nothing asked");
	on.inner.viewportOnly = false;
	on.inner.eyes = nullptr;
	Check(on.Round() == "inner1;|inner0;" && on.counters.noEyes == 1 && on.counters.today == 4, "on, no eye data (the test mode): today's");
}

void TestTwin() {
	Section("On: the second eye through the twin, which stays bound");
	Rig on(st::Mode::kOn);
	Check(on.Round() == "bound;twin(5,0);view;proj;bind(9);eye(-0.1250,-0.0000,-0.0000,-0.0000);vp1;|leave;vp0;",
	      "the twin bound, D = -o x P00 into the eye register (the zeros negative: -o times 0), the second viewport; back: the eye register left "
	      "(zero), the first viewport, the twin kept; the eye switch not called");
	Check(on.counters.twin == 1 && on.counters.binds == 1 && on.counters.today == 0, "counted as a twin switch that bound the twin");
	Check(on.Round() == "bound;twin(9,0);view;proj;eye(-0.1250,-0.0000,-0.0000,-0.0000);vp1;|leave;vp0;",
	      "the next draw of the same program finds its twin bound (the engine binds a program only when it changes): no program change, "
	      "only the eye register and the viewports");
	Check(on.counters.twin == 2 && on.counters.binds == 1, "two twin switches, one bind");
	on.device.bound = 5;
	on.device.info = st::TwinInfo{};
	Check(on.Round() == "bound;twin(5,0);inner1;|inner0;", "the next draw without a twin goes today's way again: the path does not stick");
	on.device.info = st::TwinInfo{9, 0};
	on.inner.viewportOnly = true;
	on.device.bound = 9;
	Check(on.Round() == "inner1;|inner0;" && on.counters.follower == 1,
	      "a camera follower with the twin still bound: today's viewport-only switch, the twin drawing with its zero eye register as the program would");
}

void TestClone() {
	Section("Clone: today's switch, the second eye drawn by the program's copy");
	Rig clone(st::Mode::kClone);
	Check(clone.Round() == "bound;twin(5,1);inner1;bind(9);|inner0;bind(5);" && clone.counters.clone == 1,
	      "the copy asked for, bound after the switch, the program back after the switch back");
	clone.device.info = st::TwinInfo{};
	Check(clone.Round() == "bound;twin(5,1);inner1;|inner0;" && clone.counters.noTwin == 1, "no copy: today's alone");
}

void TestCheckMode() {
	Section("Check: today's switch, the re-apply's ModelViewProj against the first eye's plus D");
	Rig check(st::Mode::kCheck);
	check.device.info = st::TwinInfo{9, 4};
	check.inner.carried = true;
	for (int i = 0; i < 4 * eye::kCarriedRegisters; ++i) {
		check.pairs.before[i] = 0.25f * static_cast<float>(i);
		check.pairs.second[i] = check.pairs.before[i];
	}
	check.pairs.valid = std::uint64_t{0xF} << 4;  // c4..c7 re-applied (or carried) for the second eye
	check.pairs.second[4 * 4 + 3] += -0.125f;     // register 4's .w moved by D[0]
	Check(check.Round() == "bound;twin(5,0);inner1;view;proj;|inner0;", "today's switch, then the view and the projection read for D");
	Check(check.counters.check.checked == 1 && check.counters.check.outside == 0 && check.counters.check.worstAbsolute == 0.0f &&
	          check.counters.check.xyzDiffer == 0 && check.counters.check.same == 0,
	      "the second eye (the pairs' second values) is the first plus D: inside");
	check.pairs.second[4 * 5 + 3] += 0.5f;
	check.Round();
	Check(check.counters.check.checked == 2 && check.counters.check.outside == 1 && check.counters.check.worstAbsolute == 0.5f,
	      "register 5's .w off by 0.5 where D is 0: outside");
	check.pairs.valid = 0;
	check.Round();
	Check(check.counters.check.checked == 3 && check.counters.check.same == 1 && check.counters.check.outside == 1,
	      "no pair for c4..c7: the second eye has the first eye's registers - counted apart, not outside");
	check.pairs.valid = std::uint64_t{0xF} << 4;
	check.inner.carried = false;
	check.Round();
	check.inner.carried = true;
	check.device.info = st::TwinInfo{9, 45};
	check.Round();
	check.device.info = st::TwinInfo{0, 4};
	check.Round();
	Check(check.counters.check.checked == 3, "not checked: registers not read back, ModelViewProj beyond c47, a program without a twin");
}

void TestLine() {
	Section("The summary line, and what a new window keeps");
	st::Counters c;
	c.twin = 7;
	c.today = 3;
	c.noTwin = 1;
	c.noProgram = 2;
	c.made = 300;
	c.binds = 2;
	c.refusedBy[static_cast<int>(st::Verdict::kInstanced)] = 27;
	char line[1024];
	st::FormatCounters(st::Mode::kOn, c, line, sizeof(line));
	Check(std::strcmp(line, "Route: stereo twin (on) - second eyes: 7 through the twin (2 of them binding it), 0 by the copy, 3 today's way (0 without eye "
	                        "data, 0 camera followers, 2 without a vertex program, 1 without a twin); programs so far: 300 made, 27 refused (a program "
	                        "with InstanceData)") == 0,
	      "on: the switches by way and reason, the programs made and refused by verdict");
	std::printf("  %s\n", line);
	c.check.checked = 5;
	c.check.same = 1;
	c.check.worstAbsolute = 0.0005f;
	c.check.worstRelative = 0.008f;
	c.createFailed = 1;
	st::FormatCounters(st::Mode::kCheck, c, line, sizeof(line));
	Check(std::strstr(line, ", 1 the device would not make, 0 without byte code; check: 5 draws, 1 with the first eye's registers, 0 with x/y/z differing, "
	                        "0 off by more than 5 % of D, the worst .w off by 0.0005 (0.008 of D)") != nullptr,
	      "check: the device's refusals and the check's totals");
	char small[40];
	Check(st::FormatCounters(st::Mode::kCheck, c, small, sizeof(small)) > 0 && std::strlen(small) == sizeof(small) - 1, "a short buffer: cut, ended");
	c.ResetWindow();
	Check(c.twin == 0 && c.binds == 0 && c.today == 0 && c.noTwin == 0 && c.check.checked == 0 && c.made == 300 && c.createFailed == 1 &&
	          c.refusedBy[static_cast<int>(st::Verdict::kInstanced)] == 27,
	      "a new window: the switches and the check from zero, the programs kept");
}

}  // namespace

int main() {
	TestOffAndToday();
	TestTwin();
	TestClone();
	TestCheckMode();
	TestLine();
	return Failures();
}
