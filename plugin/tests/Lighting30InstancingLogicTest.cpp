// [Route] DrawInstancing for the one pass (plugin/src/Lighting30InstancingLogic.h): the program kinds, the rows
// that move a copy into the leader's model space, and mode 1's comparison of a copy's upload with the leader's
// taken through those rows - against states built here the way Lighting30Shader::SetupTransformations
// 0x007FB6F0 builds them (the lights into each object's model space, the radius divided by its scale).

#include "Check.h"
#include "Lighting30InstancingLogic.h"

#include <cmath>
#include <cstring>
#include <string>

namespace di = obng::plugin::draw_instancing;

namespace {

struct World {
	float rotation[9];
	float translation[3];
	float scale;
};

World Turned(float degrees, float x, float y, float z, float scale) {
	const float a = degrees * 3.14159265f / 180.0f;
	const float c = std::cos(a), s = std::sin(a);
	return World{{c, -s, 0.0f, s, c, 0.0f, 0.0f, 0.0f, 1.0f}, {x, y, z}, scale};
}

const float kOrigin[3] = {-192000.0f, -33000.0f, 0.0f};
const float kOwn[4] = {-191800.0f, -33400.0f, 35.0f, 0.9f};

di::InstanceRows Rows(const World& w) {
	return di::PackWorld(w.rotation, w.translation, w.scale, kOrigin);
}

// The scene a test draws in: a view-projection, the sun's direction, two point lights and the eye (world
// space, relative to the origin as the packed rows are).
struct Scene {
	float viewProj[4][4];
	float sun[3];
	float points[2][4];  // position and radius
	float eye[3];
};

Scene MakeScene() {
	Scene s{};
	const float vp[4][4] = {{0.9f, 0.1f, 0.0f, 10.0f}, {0.0f, 0.8f, 0.3f, -4.0f}, {0.1f, 0.0f, 0.01f, 2.0f}, {0.0f, 0.2f, 0.9f, 300.0f}};
	std::memcpy(s.viewProj, vp, sizeof(vp));
	const float sun[3] = {0.3f, -0.4f, -0.866f};
	std::memcpy(s.sun, sun, sizeof(sun));
	const float points[2][4] = {{-180.0f, -350.0f, 120.0f, 600.0f}, {-260.0f, -300.0f, 90.0f, 400.0f}};
	std::memcpy(s.points, points, sizeof(points));
	s.eye[0] = -150.0f, s.eye[1] = -420.0f, s.eye[2] = 140.0f;
	return s;
}

// What the engine uploads for an object with this world in this scene.
di::OnePassState Upload(const Scene& scene, const World& w) {
	di::OnePassState st{};
	const di::InstanceRows rows = Rows(w);
	float vp[4][4];
	std::memcpy(vp, scene.viewProj, sizeof(vp));
	const di::Mat4 mvp = di::Product(di::ToMat4FromRows(vp), di::ToMat4(rows));
	for (int r = 0; r < 4; ++r) {
		for (int c = 0; c < 4; ++c) {
			st.vs[r][c] = static_cast<float>(mvp.m[r][c]);
		}
	}
	st.vs[15][0] = 5000.0f, st.vs[15][1] = 3000.0f, st.vs[15][2] = 1.0f;
	st.vs[16][0] = 0.2f, st.vs[16][1] = 0.25f, st.vs[16][2] = 0.3f, st.vs[16][3] = 1.0f;
	di::Mat4 inv;
	di::InvertAffine(rows, &inv);
	st.ps[0][0] = 0.1f, st.ps[0][1] = 0.1f, st.ps[0][2] = 0.12f, st.ps[0][3] = 1.0f;
	st.ps[3][0] = 1.0f;
	st.ps[5][0] = st.ps[5][1] = st.ps[5][2] = 1.0f;
	st.ps[6][0] = 1.0f, st.ps[6][1] = 2.0f, st.ps[6][2] = 10.0f;
	// The sun: colour, then -direction into model space, normalised.
	st.ps[9][0] = 0.8f, st.ps[9][1] = 0.7f, st.ps[9][2] = 0.6f, st.ps[9][3] = 1.0f;
	double d[3];
	for (int r = 0; r < 3; ++r) {
		d[r] = -(inv.m[r][0] * scene.sun[0] + inv.m[r][1] * scene.sun[1] + inv.m[r][2] * scene.sun[2]);
	}
	const double len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
	for (int r = 0; r < 3; ++r) {
		st.ps[10][r] = static_cast<float>(d[r] / len);
	}
	for (int i = 0; i < 2; ++i) {
		float* colour = st.ps[11 + 2 * i];
		colour[0] = 0.5f + 0.1f * i, colour[1] = 0.3f, colour[2] = 0.1f, colour[3] = 1.0f;
		double p[3];
		di::TransformPoint(inv, scene.points[i], p);
		float* data = st.ps[12 + 2 * i];
		for (int r = 0; r < 3; ++r) {
			data[r] = static_cast<float>(p[r]);
		}
		data[3] = scene.points[i][3] / w.scale;
	}
	double e[3];
	di::TransformPoint(inv, scene.eye, e);
	for (int r = 0; r < 3; ++r) {
		st.ps[1][r] = static_cast<float>(e[r]);
	}
	st.ps[1][3] = 1.0f;
	st.textures[0] = 0x1000, st.textures[1] = 0x2000;
	st.vertexShader = 0x3000, st.pixelShader = 0x4000, st.declaration = 0x5000;
	return st;
}

}  // namespace

int main() {
	Section("The program kinds");
	Check(di::OnePassKindOf(di::kSm3PlainSize, di::kSm3PlainHash) == di::ProgramKind::kSm3Plain, "SM3000.vso by size and hash");
	Check(di::OnePassKindOf(di::kSm3ColourSize, di::kSm3ColourHash) == di::ProgramKind::kSm3Colour, "SM3002.vso by size and hash");
	Check(di::OnePassKindOf(di::kSm3PlainSize, di::kSm3ColourHash) == di::ProgramKind::kNone && di::OnePassKindOf(996, 0x55A67685u) == di::ProgramKind::kNone,
	      "a size with another's hash, and SLS2003.vso: none of the one pass");
	Check(di::OnePass(di::ProgramKind::kSm3Plain) && di::OnePass(di::ProgramKind::kSm3Colour) && !di::OnePass(di::ProgramKind::kSls2003) &&
	          !di::OnePass(di::ProgramKind::kNone),
	      "which kinds are the one pass's");
	Check(di::OnePassKindOf(di::kSm3ShadowSize, di::kSm3ShadowHash) == di::ProgramKind::kSm3Shadow &&
	          di::OnePassKindOf(di::kSm3ShadowColourSize, di::kSm3ShadowColourHash) == di::ProgramKind::kSm3ShadowColour,
	      "SM3004.vso and SM3006.vso: the projected shadow's pair");
	Check(di::OnePass(di::ProgramKind::kSm3Shadow) && di::OnePassShadow(di::ProgramKind::kSm3ShadowColour) && !di::OnePassShadow(di::ProgramKind::kSm3Colour),
	      "the shadow pair is the one pass's and reads the shadow rows");
	Check(std::string(di::ProgramKindName(di::ProgramKind::kSm3ShadowColour)) == "SM3006" && std::string(di::ProgramKindName(di::ProgramKind::kSm3Colour)) == "SM3002" && std::string(di::ProgramKindName(di::ProgramKind::kNone)) == "other", "names");

	Section("The rows into the leader's model space");
	{
		const World leader = Turned(30.0f, -191500.0f, -33200.0f, 40.0f, 1.2f);
		const World copy = Turned(-75.0f, -191800.0f, -33400.0f, 35.0f, 0.9f);
		di::InstanceData m{};
		Check(di::RelativeRows(Rows(leader), Rows(copy), kOwn, &m), "made");
		// A vertex of the copy taken through M and then the leader's world lands where the copy's world puts it.
		const float v[3] = {12.0f, -7.0f, 30.0f};
		double viaM[3];
		di::Mat4 mm{};
		for (int r = 0; r < 3; ++r) {
			for (int c = 0; c < 4; ++c) {
				mm.m[r][c] = m.world.r[r][c];
			}
		}
		mm.m[3][3] = 1.0;
		di::TransformPoint(mm, v, viaM);
		const float viaMf[3] = {static_cast<float>(viaM[0]), static_cast<float>(viaM[1]), static_cast<float>(viaM[2])};
		double atLeader[3];
		di::TransformPoint(di::ToMat4(Rows(leader)), viaMf, atLeader);
		double atCopy[3];
		di::TransformPoint(di::ToMat4(Rows(copy)), v, atCopy);
		Check(std::fabs(atLeader[0] - atCopy[0]) < 1e-3 && std::fabs(atLeader[1] - atCopy[1]) < 1e-3 && std::fabs(atLeader[2] - atCopy[2]) < 1e-3,
		      "leader x M = the copy's world");
		Check(m.extra[0] == kOwn[0] && m.extra[3] == kOwn[3], "the fourth row the copy's own translation and scale");
		di::InstanceData self{};
		di::RelativeRows(Rows(leader), Rows(leader), kOwn, &self);
		Check(std::fabs(self.world.r[0][0] - 1.0f) < 1e-6f && std::fabs(self.world.r[1][1] - 1.0f) < 1e-6f && std::fabs(self.world.r[0][3]) < 1e-3f,
		      "the leader against itself: the identity");
		World flat = leader;
		flat.scale = 0.0f;
		Check(!di::RelativeRows(Rows(flat), Rows(copy), kOwn, &m), "a singular leader: refused");
	}

	Section("Mode 1: a copy under the same lights is the leader taken through M");
	const Scene scene = MakeScene();
	const World leader = Turned(30.0f, -191500.0f, -33200.0f, 40.0f, 1.2f);
	const World copy = Turned(-75.0f, -191800.0f, -33400.0f, 35.0f, 0.9f);
	const di::OnePassState l = Upload(scene, leader);
	const di::OnePassState c = Upload(scene, copy);
	di::OnePassErrors e;
	Check(di::CompareOnePass(l, c, Rows(leader), Rows(copy), nullptr, &e), "compared");
	Check(e.mvp < 1e-5 && e.direction < 1e-9 && e.points < 1e-2 && e.eye < 1e-5, "every rebuilt register within float rounding");
	Check(e.equal && e.firstApart == -1 && e.textures && e.programs && !di::OnePassApart(e), "nothing apart");
	{
		di::OnePassErrors same;
		di::CompareOnePass(l, l, Rows(leader), Rows(leader), nullptr, &same);
		Check(same.mvp < 1e-9 && same.points < 1e-3 && !di::OnePassApart(same), "the leader against itself");
	}

	Section("Mode 1: what is apart");
	{
		Scene other = scene;
		other.points[1][0] += 50.0f;  // the copy under another light set
		di::OnePassErrors o;
		di::CompareOnePass(l, Upload(other, copy), Rows(leader), Rows(copy), nullptr, &o);
		Check(o.points > di::kOnePassPointTolerance && o.direction < 1e-9 && di::OnePassApart(o), "a point light elsewhere: the points apart, the sun not");
		Scene radius = scene;
		radius.points[0][3] = 650.0f;
		di::CompareOnePass(l, Upload(radius, copy), Rows(leader), Rows(copy), nullptr, &o);
		Check(o.points > di::kOnePassPointTolerance, "another radius");
		Scene sun = scene;
		sun.sun[0] = 0.5f;
		di::CompareOnePass(l, Upload(sun, copy), Rows(leader), Rows(copy), nullptr, &o);
		Check(o.direction > di::kOnePassDirectionTolerance, "another sun");
		Scene eye = scene;
		eye.eye[2] += 30.0f;
		di::CompareOnePass(l, Upload(eye, copy), Rows(leader), Rows(copy), nullptr, &o);
		Check(o.eye > di::kOnePassRowTolerance && o.points < 1e-2, "another eye");
		di::OnePassState m = c;
		m.ps[11][0] = 0.9f;  // a light's colour
		di::CompareOnePass(l, m, Rows(leader), Rows(copy), nullptr, &o);
		Check(!o.equal && o.firstApart == 11 && o.points < 1e-2, "a light's colour: not equal");
		m = c;
		m.ps[3][0] = 0.5f;  // the material's alpha
		di::CompareOnePass(l, m, Rows(leader), Rows(copy), nullptr, &o);
		Check(!o.equal, "the material's alpha");
		m = c;
		m.ps[6][1] = 1.0f;  // one point light fewer
		di::CompareOnePass(l, m, Rows(leader), Rows(copy), nullptr, &o);
		Check(!o.equal, "the light count");
		m = c;
		m.vs[16][0] = 0.9f;  // the fog colour
		di::CompareOnePass(l, m, Rows(leader), Rows(copy), nullptr, &o);
		Check(!o.equal && o.firstApart == 116, "the fog: vertex c16 named as 116");
		m = c;
		m.ps[24][0] = 123.0f;  // a register past the lights the leader has: not looked at
		di::CompareOnePass(l, m, Rows(leader), Rows(copy), nullptr, &o);
		Check(o.equal && !di::OnePassApart(o), "registers past the light count are not compared");
		m = c;
		m.textures[1] = 0x2001;
		di::CompareOnePass(l, m, Rows(leader), Rows(copy), nullptr, &o);
		Check(!o.textures && o.equal, "another normal map");
		m = c;
		m.pixelShader = 0x4001;
		di::CompareOnePass(l, m, Rows(leader), Rows(copy), nullptr, &o);
		Check(!o.programs && di::OnePassApart(o), "another pixel program");
		m = c;
		m.vs[1][2] += 0.5f;
		di::CompareOnePass(l, m, Rows(leader), Rows(copy), nullptr, &o);
		Check(o.mvp > di::kOnePassRowTolerance, "a ModelViewProj row apart");
		World flat = leader;
		flat.scale = 0.0f;
		Check(!di::CompareOnePass(l, c, Rows(flat), Rows(copy), nullptr, &o) && !di::CompareOnePass(l, c, Rows(leader), Rows(flat), nullptr, &o), "a singular world: not compared");
	}

	Section("Mode 1: the projected shadow's rows are the copy's own world");
	{
		double world[4][4];
		const World& w = copy;
		di::WorldRows(w.rotation, w.translation, w.scale, world);
		di::OnePassState ls = l, cs = c;
		for (int r = 0; r < 4; ++r) {
			for (int k = 0; k < 4; ++k) {
				cs.vs[21 + r][k] = static_cast<float>(world[r][k]);
			}
		}
		ls.vs[25][0] = cs.vs[25][0] = 7.0f, ls.vs[26][3] = cs.vs[26][3] = 2.0f;
		di::OnePassErrors o;
		di::CompareOnePass(ls, cs, Rows(leader), Rows(copy), world, &o);
		Check(o.shadowRows < 1e-7 && o.equal && !di::OnePassApart(o), "the copy's own rows: nothing apart");
		cs.vs[22][3] += 5.0f;
		di::CompareOnePass(ls, cs, Rows(leader), Rows(copy), world, &o);
		Check(o.shadowRows > di::kOnePassRowTolerance && di::OnePassApart(o), "a row off: apart");
		cs.vs[22][3] -= 5.0f;
		cs.vs[26][3] = 3.0f;
		di::CompareOnePass(ls, cs, Rows(leader), Rows(copy), world, &o);
		Check(!o.equal && o.firstApart == 126, "another ShadowProjTransform: not equal");
		di::CompareOnePass(ls, cs, Rows(leader), Rows(copy), nullptr, &o);
		Check(o.equal && o.shadowRows == 0.0, "without the shadow pair the rows are not looked at");
	}

	Section("The counts and the line");
	{
		Check(di::CountOf(1.0f, 8) == 1 && di::CountOf(-3.0f, 8) == 0 && di::CountOf(12.0f, 8) == 8 && di::CountOf(2.4f, 8) == 2, "a count clamped");
		di::OnePassVerify v;
		v.Note(e);
		di::OnePassErrors bad = e;
		bad.mvp = 1e-3;
		bad.textures = false;
		v.Note(bad);
		Check(v.checked[0] == 2 && v.over[0] == 1 && v.largest[0] == 1e-3 && v.over[static_cast<int>(di::OnePassCompared::kTextures)] == 1 &&
		          v.over[static_cast<int>(di::OnePassCompared::kEqual)] == 0,
		      "checked, over and the largest");
		char line[600];
		di::FormatOnePassVerify(v, line, sizeof(line));
		const std::string s = line;
		Check(s.find("verify (one pass) - ModelViewProj 2 checked, 1 over (largest 1.00e-03)") != std::string::npos && s.find("; textures 2 checked, 1 over") != std::string::npos,
		      "the line");
	}
	return Failures();
}
