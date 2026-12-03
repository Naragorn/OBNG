// The second eye through a twin program (plugin/src/StereoTwinLogic.h): the
// eye register's value D, the claim it rests on - the moved view changes
// W x V x P in its translation row only, by D - computed the way the engine
// computes it, the check of the re-apply's registers, the path a switch
// takes in every mode, and the INI's modes.

#include "Check.h"
#include "StereoTwinLogic.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace st = obng::plugin::stereo_twin;
namespace eye = obng::plugin::stereo_eye_switch;

namespace {

using Matrix = float[16];  // a D3DMATRIX in row order

void Multiply(const float* a, const float* b, float* out) {
	for (int i = 0; i < 4; ++i) {
		for (int j = 0; j < 4; ++j) {
			out[4 * i + j] = a[4 * i] * b[j] + a[4 * i + 1] * b[4 + j] + a[4 * i + 2] * b[8 + j] + a[4 * i + 3] * b[12 + j];
		}
	}
}

// A rotation about the axis (1, 2, 3) by 0.7 rad, a world translation far from the origin.
void Rotation(float angle, float* out) {
	const double n = std::sqrt(14.0);
	const double x = 1.0 / n, y = 2.0 / n, z = 3.0 / n, c = std::cos(angle), s = std::sin(angle), t = 1.0 - c;
	const double r[9] = {t * x * x + c, t * x * y + s * z, t * x * z - s * y, t * x * y - s * z, t * y * y + c,
	                     t * y * z + s * x, t * x * z + s * y, t * y * z - s * x, t * z * z + c};
	std::memset(out, 0, 16 * sizeof(float));
	for (int i = 0; i < 3; ++i) {
		for (int j = 0; j < 3; ++j) {
			out[4 * i + j] = static_cast<float>(r[3 * i + j]);
		}
	}
	out[15] = 1.0f;
}

// A view at a camera far out in the world: rows = the camera's axes as columns, translation -eye x axes.
void View(const float* rotation, const float camera[3], float* out) {
	std::memset(out, 0, 16 * sizeof(float));
	for (int i = 0; i < 3; ++i) {
		for (int j = 0; j < 3; ++j) {
			out[4 * i + j] = rotation[4 * j + i];  // the transpose
		}
	}
	for (int j = 0; j < 3; ++j) {
		out[12 + j] = -(camera[0] * out[j] + camera[1] * out[4 + j] + camera[2] * out[8 + j]);
	}
	out[15] = 1.0f;
}

// An off-centre D3D projection, left-handed, as a headset's eye has.
void Projection(float* out) {
	const float p[16] = {0.92f, 0.0f, 0.0f, 0.0f, 0.0f, 0.83f, 0.0f, 0.0f, -0.11f, 0.04f, 1.00005f, 1.0f, 0.0f, 0.0f, -10.0005f, 0.0f};
	std::memcpy(out, p, sizeof(p));
}

// The registers the engine uploads for M: register k holds column k.
void Registers(const float* m, float* out) {
	for (int k = 0; k < 4; ++k) {
		for (int i = 0; i < 4; ++i) {
			out[4 * k + i] = m[4 * i + k];
		}
	}
}

void TestEyeShift() {
	Section("D: the second eye's shift in clip space");
	Matrix p;
	Projection(p);
	const eye::ViewAxes identity{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
	st::Shift s = st::EyeShift(identity, eye::Vec3{0.063f, 0.0f, 0.0f}, p);
	Check(s.d[0] == -0.063f * 0.92f && s.d[1] == 0.0f && s.d[2] == 0.0f && s.d[3] == 0.0f, "an offset along the camera's right: D = (-o P11, 0, 0, 0)");
	s = st::EyeShift(identity, eye::Vec3{0.0f, 0.0f, 0.01f}, p);
	Check(s.d[0] == -0.01f * -0.11f && s.d[1] == -0.01f * 0.04f && s.d[2] == -0.01f * 1.00005f && s.d[3] == -0.01f,
	      "an offset along the view direction: the off-centre terms, depth and w move");
	Check(st::EyeShift(identity, eye::Vec3{0, 0, 0}, p).d[0] == 0.0f, "no offset, no shift");
}

// The claim under the twin, as the engine computes in single precision: W x V1 x P against W x V x P.
void TestOnlyTheTranslationRowMoves() {
	Section("The moved view changes W x V x P in the registers' .w only, by D");
	Matrix rot, view, world, p, wv, mvp0, wv1, mvp1, view1, regs0, regs1;
	Rotation(0.7f, rot);
	const float camera[3] = {41235.5f, -18250.25f, 3011.75f};
	View(rot, camera, view);
	Rotation(-1.3f, world);
	world[12] = 41240.0f;  // an object a few units from the camera
	world[13] = -18245.5f;
	world[14] = 3005.0f;
	Projection(p);
	Multiply(world, view, wv);
	Multiply(wv, p, mvp0);
	const eye::ViewAxes axes = eye::AxesOf(view);
	const eye::Vec3 offset{0.063f * axes.right.x, 0.063f * axes.right.y, 0.063f * axes.right.z};
	float inverse[16] = {};
	const eye::TranslationRows moved = eye::ShiftedRows(eye::RowsOf(view, inverse), axes, offset);
	std::memcpy(view1, view, sizeof(view1));
	eye::WriteRows(moved, view1, inverse);
	Multiply(world, view1, wv1);
	Multiply(wv1, p, mvp1);
	Registers(mvp0, regs0);
	Registers(mvp1, regs1);
	const st::Shift s = st::EyeShift(axes, offset, p);
	const st::CheckResult r = st::CheckRegisters(regs0, regs1, s);
	Check(r.xyzSame, "x, y, z of all four registers the same bits");
	Check(r.worstAbsolute < 0.01f, "the .w differ by D within the rounding of a view row at 40 000 units");
	std::printf("  (largest difference %.6g, %.3g of D)\n", static_cast<double>(r.worstAbsolute), static_cast<double>(r.worstRelative));
}

void TestCheck() {
	Section("The check of one switched draw, and its totals");
	float first[16];
	for (int i = 0; i < 16; ++i) {
		first[i] = 0.5f * static_cast<float>(i) - 3.0f;
	}
	const st::Shift s{{-0.06f, 0.0f, 0.002f, 0.0f}};
	float second[16];
	std::memcpy(second, first, sizeof(second));
	for (int k = 0; k < 4; ++k) {
		second[4 * k + 3] = first[4 * k + 3] + s.d[k];
	}
	st::CheckResult r = st::CheckRegisters(first, second, s);
	Check(r.xyzSame && r.worstAbsolute == 0.0f && r.worstRelative == 0.0f, "the second eye exactly the first plus D");
	second[4] += 1e-6f;
	Check(!st::CheckRegisters(first, second, s).xyzSame, "one .x off: not the same");
	second[4] = first[4];
	second[11] += 0.5f;
	r = st::CheckRegisters(first, second, s);
	Check(r.xyzSame && r.worstAbsolute == 0.5f && r.worstRelative == 0.5f / 0.002f, "a .w off by 0.5: absolute 0.5, relative to D[2]");
	second[11] = first[11] + s.d[2];
	second[15] += 0.25f;
	Check(st::CheckRegisters(first, second, s).worstRelative == 0.25f / 1e-6f, "a zero D: relative to 1e-6");
	st::CheckCounts counts;
	counts.Add(st::CheckResult{true, 0.001f, 0.01f}, 0.01f);
	counts.Add(st::CheckResult{false, 0.002f, 0.02f}, 0.01f);
	Check(counts.checked == 2 && counts.xyzDiffer == 1 && counts.outside == 1 && counts.worstAbsolute == 0.002f && counts.worstRelative == 0.02f,
	      "the totals: two checked, one with x/y/z differing, one above the tolerance (at it is inside), the worst kept");
}

void TestPaths() {
	Section("The path of a switch, in every mode");
	const st::Mode modes[] = {st::Mode::kOff, st::Mode::kCheck, st::Mode::kOn, st::Mode::kClone};
	int wrong = 0;
	for (const st::Mode m : modes) {
		for (const bool follows : {false, true}) {
			for (const bool twin : {false, true}) {
				const st::Path expected = follows || !twin ? st::Path::kToday
				                                           : (m == st::Mode::kOn ? st::Path::kTwin : (m == st::Mode::kClone ? st::Path::kTodayClone : st::Path::kToday));
				wrong += st::PathFor(m, follows, twin) == expected ? 0 : 1;
			}
		}
	}
	Check(wrong == 0, "16 combinations: a camera follower or a program without a twin goes today's way; on takes the twin, clone the copy");
	Check(st::PathFor(st::Mode::kOn, false, true) == st::Path::kTwin && st::PathFor(st::Mode::kCheck, false, true) == st::Path::kToday,
	      "on with a twin: the twin; check: today's");
	Check(st::ModeOf(0) == st::Mode::kOff && st::ModeOf(1) == st::Mode::kCheck && st::ModeOf(2) == st::Mode::kOn && st::ModeOf(3) == st::Mode::kClone &&
	          st::ModeOf(4) == st::Mode::kOff && st::ModeOf(-1) == st::Mode::kOff,
	      "the INI's values 0..3; anything else is off");
	Check(std::strcmp(st::ModeName(st::Mode::kClone), "clone") == 0 && std::strcmp(st::ModeName(st::Mode::kOff), "off") == 0, "the names");
	Check(!st::Checkable(-1) && st::Checkable(0) && st::Checkable(44) && !st::Checkable(45), "checkable: ModelViewProj inside c0..c47");
}

}  // namespace

int main() {
	TestEyeShift();
	TestOnlyTheTranslationRowMoves();
	TestCheck();
	TestPaths();
	return Failures();
}
