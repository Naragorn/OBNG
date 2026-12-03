// Every flow of the cull warm's decisions and walk (plugin/src/CullWarmLogic.h), over a made-up scene.

#include "Check.h"
#include "CullWarmLogic.h"

#include <cmath>
#include <map>
#include <string>
#include <vector>

using namespace obng::plugin::cull_warm;

namespace {

struct Object {
	std::uint32_t onVisible = kNiNodeOnVisible;
	bool appCulled = false;
	float radius = 10.0f;
	float centre[3] = {0.0f, 0.0f, 0.0f};
	std::vector<std::uint32_t> children;
	bool skinned = false;
	bool hasBuffer = false;
	bool lit = false;
	bool hasData = true;
};

struct Scene {
	std::map<std::uint32_t, Object> objects;
	std::vector<std::uint32_t> handed;
	bool packsOnHand = true;  // the engine's draw gives the geometry its buffer

	bool AppCulled(std::uint32_t o) { return objects[o].appCulled; }
	std::uint32_t OnVisible(std::uint32_t o) { return objects[o].onVisible; }
	float Radius(std::uint32_t o) { return objects[o].radius; }
	void Centre(std::uint32_t o, float out[3]) {
		for (int k = 0; k < 3; ++k) {
			out[k] = objects[o].centre[k];
		}
	}
	std::uint32_t ChildCount(std::uint32_t o) { return static_cast<std::uint32_t>(objects[o].children.size()); }
	std::uint32_t Child(std::uint32_t o, std::uint32_t i) { return objects[o].children[i]; }
	bool Skinned(std::uint32_t o) { return objects[o].skinned; }
	bool Cold(std::uint32_t o, bool unlitIsCold) { return objects[o].hasData && (!objects[o].hasBuffer || (unlitIsCold && !objects[o].lit)); }
	void Hand(std::uint32_t o) {
		handed.push_back(o);
		objects[o].hasBuffer = objects[o].hasBuffer || packsOnHand;
		objects[o].lit = objects[o].lit || packsOnHand;
	}

	std::uint32_t Geometry(std::uint32_t id, std::uint32_t parent) {
		objects[id].onVisible = kNiGeometryOnVisible;
		objects[parent].children.push_back(id);
		return id;
	}
	std::uint32_t Node(std::uint32_t id, std::uint32_t parent, std::uint32_t onVisible = kNiNodeOnVisible) {
		objects[id].onVisible = onVisible;
		if (parent != 0) {
			objects[parent].children.push_back(id);
		}
		return id;
	}
};

const float kBox[kPlanes][4] = {  // the planes of the box -100 .. 100 on every axis, normals pointing in
    {1, 0, 0, -100}, {-1, 0, 0, -100}, {0, 1, 0, -100}, {0, -1, 0, -100}, {0, 0, 1, -100}, {0, 0, -1, -100}};

}  // namespace

int main() {
	Section("ModeOf, KindOf");
	{
		Check(ModeOf(0) == Mode::kOff && ModeOf(1) == Mode::kVerify && ModeOf(2) == Mode::kOn && ModeOf(7) == Mode::kOff, "0 off, 1 verify, 2 on");
		Check(KindOf(kNiNodeOnVisible) == Kind::kNode && KindOf(kBSFadeNodeOnVisible) == Kind::kNode, "plain and fade nodes are walked");
		Check(KindOf(kNiGeometryOnVisible) == Kind::kGeometry && KindOf(0x00123456) == Kind::kOther, "a geometry; any other class is left alone");
	}

	Section("Rejected: the engine's test");
	{
		const float inside[3] = {0, 0, 0};
		const float beyond[3] = {150, 0, 0};
		const float touching[3] = {105, 0, 0};
		Check(!Rejected(0x3F, kBox, inside, 10.0f), "inside every plane: visited");
		Check(Rejected(0x3F, kBox, beyond, 10.0f), "wholly beyond one plane: rejected");
		Check(!Rejected(0x3F, kBox, touching, 10.0f), "straddling a plane: visited");
		const float exactly[3] = {110, 0, 0};
		Check(Rejected(0x3F, kBox, exactly, 10.0f), "d equal to -radius is the negative side (the compare is 'not -r < d')");
		Check(!Rejected(0x3D, kBox, beyond, 10.0f), "the plane it is beyond not active: visited");
		Check(!Rejected(0, kBox, beyond, 10.0f), "no plane active: visited");
		const float nan[3] = {std::nanf(""), 0, 0};
		Check(!Rejected(0x3F, kBox, nan, 10.0f), "a NaN distance is never the negative side");
		Check(!Rejected(0x3F, kBox, beyond, std::nanf("")), "nor a NaN radius");
		const float sixth[3] = {0, 0, -150};
		Check(Rejected(0x10, kBox, sixth, 10.0f) && !Rejected(0x20, kBox, sixth, 10.0f), "the plane's bit is its index (the fifth plane has it beyond, the sixth not)");
	}

	Section("Near: to the bound's nearest point");
	{
		const float eye[3] = {0, 0, 0};
		const float c[3] = {300, 400, 0};
		Check(Near(c, 10.0f, eye, 490.0f) && !Near(c, 10.0f, eye, 489.0f), "500 away with a radius of 10 is 490 away");
	}

	Section("Stamps");
	{
		static Stamps<16> s;
		Check(!s.Within(0x1000, 5, 100), "nothing noted");
		s.Note(0x1000, 5);
		Check(s.Within(0x1000, 5, 1) && s.Within(0x1000, 104, 100) && !s.Within(0x1000, 105, 100), "within the frames, not after");
		Check(!s.Within(0x2000, 5, 100) && !s.Within(0, 5, 100), "another handle, and none");
		s.Note(0x1000, 0xFFFFFFF0u);
		Check(s.Within(0x1000, 4, 100), "the frame counter's wrap");
		for (std::uint32_t h = 0x2000; h < 0x2000 + 16 * 64; h += 8) {
			s.Note(h, 6);
		}
		Check(!s.Within(0x1000, 6, 100), "a slot taken by a later handle: forgotten");
	}

	Section("The walk: cold geometries handed over within the frame's budget, the rest later");
	{
		Scene scene;
		scene.Node(1, 0);
		scene.Node(2, 1, kBSFadeNodeOnVisible);
		scene.Geometry(10, 2);
		scene.Geometry(11, 2);
		scene.Geometry(12, 1);
		static State s;
		s = State{};
		s.settings.geometriesAFrame = 2;
		s.NewFrame();
		WarmRejected(scene, 1, &s);
		Check(scene.handed == std::vector<std::uint32_t>({10, 11}), "the first two in the walk's order");
		Check(s.counts.cold == 3 && s.counts.warmed == 2 && s.counts.overBudget == 1 && s.counts.rejectedRoots == 1, "three cold, one over the budget");
		Check(s.WarmedThisFrame(10) && s.WarmedThisFrame(11) && !s.WarmedThisFrame(12), "this frame's are known to the culler");
		s.NewFrame();
		Check(!s.WarmedThisFrame(10), "not in the next frame");
		WarmRejected(scene, 1, &s);
		Check(scene.handed.size() == 3 && scene.handed[2] == 12, "the third in the next frame (the two are packed now)");
		Check(s.counts.pruned == 0, "the fade node was walked again: its two had been cold in the first frame");
		s.NewFrame();
		std::uint64_t objects = s.counts.objects;
		WarmRejected(scene, 1, &s);
		Check(scene.handed.size() == 3 && s.counts.pruned == 1 && s.counts.objects == objects + 3,
		      "the third frame: the fade node known clean and not walked below; the root, it and the third geometry looked at");
		s.NewFrame();
		objects = s.counts.objects;
		WarmRejected(scene, 1, &s);
		Check(s.counts.objects == objects + 1 && s.counts.pruned == 2, "nothing cold is left: the root is looked at, known clean, and nothing below");
	}

	Section("The walk: what is not handed over");
	{
		Scene scene;
		scene.Node(1, 0);
		scene.Geometry(10, 1);
		scene.objects[10].skinned = true;
		scene.Geometry(11, 1);
		scene.objects[11].hasBuffer = true;
		scene.objects[11].lit = true;
		scene.Geometry(17, 1);
		scene.objects[17].hasData = false;
		scene.Geometry(12, 1);
		scene.objects[12].appCulled = true;
		scene.Geometry(13, 1);
		scene.objects[13].centre[0] = 20000.0f;
		scene.Node(2, 1);
		scene.objects[2].appCulled = true;
		scene.Geometry(14, 2);
		scene.Node(3, 1);
		scene.objects[3].radius = 0.0f;
		scene.Geometry(15, 3);
		scene.Node(4, 1, 0x00777777);  // a class with its own OnVisible
		scene.Geometry(16, 4);
		scene.objects[1].children.push_back(0);  // an empty child slot
		static State s;
		s = State{};
		s.NewFrame();
		WarmRejected(scene, 1, &s);
		Check(scene.handed.empty(), "skinned, packed and lit, without data, app-culled, far, under an app-culled node, under a node without a radius, under another class: none");
		Check(s.counts.beyond == 1 && s.counts.cold == 0, "the far one counted apart");
		s.NewFrame();
		WarmRejected(scene, 1, &s);
		Check(s.counts.pruned == 1, "the whole subtree is clean now");
	}

	Section("The walk: a packed geometry that was never lit is cold too (a copy of a mesh drawn elsewhere)");
	{
		Scene scene;
		scene.Node(1, 0);
		scene.Geometry(10, 1);
		scene.objects[10].hasBuffer = true;
		static State s;
		s = State{};
		s.NewFrame();
		WarmRejected(scene, 1, &s);
		Check(scene.handed.empty(), "by default a packed geometry is warm whether lit or not");
		s.settings.unlitIsCold = true;
		s.settings.cleanFrames = 0;
		s.NewFrame();
		WarmRejected(scene, 1, &s);
		Check(scene.handed == std::vector<std::uint32_t>({10}) && scene.objects[10].lit, "asked so: handed over, and lit by the draw");
		scene.Geometry(11, 1);
		scene.objects[11].lit = true;
		s.settings.cleanFrames = 0;
		s.NewFrame();
		WarmRejected(scene, 1, &s);
		Check(scene.handed.size() == 2 && scene.handed[1] == 11, "lit without a buffer is cold as well");
	}

	Section("The walk: a geometry that stays cold after its draw is held");
	{
		Scene scene;
		scene.packsOnHand = false;
		scene.Node(1, 0);
		scene.Geometry(10, 1);
		static State s;
		s = State{};
		s.settings.holdFrames = 3;
		s.NewFrame();
		WarmRejected(scene, 1, &s);
		s.NewFrame();
		WarmRejected(scene, 1, &s);
		Check(scene.handed.size() == 1 && s.counts.stillCold == 1, "not handed over again in the next frame");
		s.NewFrame();
		WarmRejected(scene, 1, &s);
		Check(s.counts.pruned == 1, "and its subtree counts as clean meanwhile");
		s.settings.cleanFrames = 0;
		s.NewFrame();
		WarmRejected(scene, 1, &s);
		Check(scene.handed.size() == 2, "after the hold it is tried again");
	}

	Section("The walk: the object budget and the depth cut the frame's walks");
	{
		Scene scene;
		scene.Node(1, 0);
		for (std::uint32_t i = 0; i < 10; ++i) {
			scene.Geometry(100 + i, 1);
			scene.objects[100 + i].hasBuffer = true;
			scene.objects[100 + i].lit = true;
		}
		scene.Geometry(200, 1);
		static State s;
		s = State{};
		s.settings.objectsAFrame = 5;
		s.NewFrame();
		WarmRejected(scene, 1, &s);
		Check(s.cut && scene.handed.empty() && s.counts.objects == 5, "cut after five objects");
		WarmRejected(scene, 1, &s);
		Check(s.counts.rejectedRoots == 1, "a cut frame looks below no further rejected object");
		s.NewFrame();
		Check(s.counts.cutShort == 1 && !s.cut, "counted, and the next frame starts fresh");
		Check(!s.clean.Within(1, s.frame, 100), "a cut walk marks nothing clean");
		s.settings.objectsAFrame = 4000;
		WarmRejected(scene, 1, &s);
		Check(scene.handed == std::vector<std::uint32_t>({200}), "with room the cold one is reached");

		Scene deep;
		deep.Node(1, 0);
		for (std::uint32_t i = 2; i < 60; ++i) {
			deep.Node(i, i - 1);
		}
		deep.Geometry(500, 59);
		static State d;
		d = State{};
		d.NewFrame();
		WarmRejected(deep, 1, &d);
		Check(d.cut && deep.handed.empty(), "deeper than the limit: cut, nothing handed over");
		WarmWalk(deep, 0, &d);
		Check(d.counts.objects == 49, "a null object is not counted");
	}

	Section("The per-frame list never overruns");
	{
		Scene scene;
		scene.Node(1, 0);
		for (std::uint32_t i = 0; i < kWarmedAFrameAtMost + 5; ++i) {
			scene.Geometry(1000 + i, 1);
		}
		static State s;
		s = State{};
		s.settings.geometriesAFrame = 1000;
		s.NewFrame();
		WarmRejected(scene, 1, &s);
		Check(scene.handed.size() == kWarmedAFrameAtMost && s.counts.overBudget == 5, "at most the list's size a frame whatever the setting");
	}

	Section("FormatSummary");
	{
		Counts c;
		c.frames = 100;
		c.rejectedRoots = 5000;
		c.objects = 12000;
		c.pruned = 4000;
		c.warmed = 300;
		c.overBudget = 20;
		c.beyond = 7;
		c.stillCold = 2;
		c.cutShort = 1;
		char line[700];
		FormatSummary(c, Mode::kOn, line, sizeof(line));
		const std::string text(line);
		Check(text.find("(on) - 100 frames; a frame: 50.0 rejected objects looked below, 120.0 objects walked, 40.0 subtrees known clean") != std::string::npos, "the walk a frame");
		Check(text.find("300 warmed, 20 cold left for later, 7 beyond the distance, 2 still cold after their draw (held); 1 frames cut") != std::string::npos, "the geometries");
		c.verified = 5000;
		c.mismatches = 3;
		FormatSummary(c, Mode::kVerify, line, sizeof(line));
		Check(std::string(line).find("(verify) - 100 frames; the frustum test compared with the walk for 5000 geometries, 3 mismatches") != std::string::npos, "verify");
		FormatSummary(Counts{}, Mode::kOn, line, sizeof(line));
		Check(std::string(line).find("0 frames") != std::string::npos, "empty: no division by zero");
	}
	return Failures();
}
