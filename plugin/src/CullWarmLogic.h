#pragma once
// [Route] CullWarm (CullWarm.cpp): what the eye pass's cull walk rejects by the frustum, but is near enough to be seen
// after a turn of the head, is drawn ahead of time - a few geometries a frame - so that the work of a first draw is
// not paid in the frame the head turns.
//
// Measured (docs/decomp-audit-2026-12-03.md, "The spike frames, frame by frame"): the frame that turns to a heading not
// seen yet is 12 - 32 ms of scene pass against 4.4 in Anvil's harbour; up to 9 ms of it are vertex and index buffers
// made and packed at their first draw (NiDX9Renderer::PackGeometryBuffer 0x00767B40 and below), more is DXVK's
// upload of them and of their textures at that draw.
//
// How: NiCullingProcess::Process 0x0070DFB0 tests an object's world bound against the active frustum planes and
// visits it only when no plane has it on its negative side (read; Rejected below is that test). For a rejected
// object the route walks the subtree itself - through plain nodes and fade nodes, by the rules NiAVObject::Cull
// 0x007073D0 and NiNode::OnVisible 0x0070AB40 apply (not app-culled; a node with a bound radius) - and hands each
// geometry that is cold - it has no renderer buffer yet (NiGeometryData +0x38 null) or was never lit (NiAVObject's
// flag 0x80 clear: BSShaderAccumulator::RegisterObject 0x007AD270 sets it after the geometry's lights are made, and
// only NiGeometry::UpdateWorldBound 0x00722AA0 clears it, when the bound moved) -, is not skinned and lies within a
// distance of the eye to the culling process as the walk would have (the geometry's own OnVisible:
// NiCullingProcess::Append). The engine then draws it this frame by its normal path, outside the frustum: clipped,
// but packed, uploaded, lit and with its pass list built. (Measured 2026-12-03: with the buffer alone as the mark
// the first packs left the turn's frames and 775 - 1 500 geometries a frame were still lit for the first time -
// copies of a mesh share the buffer, not the lights.)
// Class B: the same first draws, earlier and in another frame; nothing drawn where the eye sees it.
//
// The decisions and the walk over a port of plain values; 64-bit clean (objects are 32-bit handles).
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::plugin::cull_warm {

enum class Mode : std::uint8_t {
	kOff = 0,
	kVerify = 1,  // nothing warmed; the frustum test below compared with what the engine's walk did for every geometry
	kOn = 2,
};

constexpr Mode ModeOf(int value) {
	return value == 1 ? Mode::kVerify : value == 2 ? Mode::kOn : Mode::kOff;
}

// ---- The engine's frustum test ----------------------------------------------------------------------------------

constexpr int kPlanes = 6;

// NiCullingProcess::Process 0x0070DFB0 with NiBound::WhichSide 0x0047DA70 (read 2026-12-03): for every plane whose
// bit is set in the active state, the bound centre's distance d = ((n.y c.y + n.x c.x) + n.z c.z) - constant, each
// step rounded to a float (the game's x87 runs at 24 bits); the object is on the negative side when d <= -radius
// (an ordered compare: never with a NaN), and is then not visited. A positive side only frees the children of the
// plane; it does not change this answer.
inline bool Rejected(std::uint32_t activePlanes, const float planes[kPlanes][4], const float centre[3], float radius) {
	for (int i = 0; i < kPlanes; ++i) {
		if ((activePlanes & (1u << i)) == 0) {
			continue;
		}
		const float yx = planes[i][1] * centre[1] + planes[i][0] * centre[0];
		const float dot = yx + planes[i][2] * centre[2];
		const float d = dot - planes[i][3];
		if (d <= -radius) {
			return true;
		}
	}
	return false;
}

// ---- What an object is, by its OnVisible body (vtable slot +0x7C) -------------------------------------------------

constexpr std::uint32_t kNiNodeOnVisible = 0x0070AB40;
constexpr std::uint32_t kBSFadeNodeOnVisible = 0x004A0920;
constexpr std::uint32_t kNiGeometryOnVisible = 0x007227A0;  // NiCullingProcess::Append 0x0070E1A0 of the geometry

enum class Kind : std::uint8_t { kOther, kNode, kGeometry };

constexpr Kind KindOf(std::uint32_t onVisible) {
	return onVisible == kNiGeometryOnVisible ? Kind::kGeometry
	       : onVisible == kNiNodeOnVisible || onVisible == kBSFadeNodeOnVisible ? Kind::kNode : Kind::kOther;
}

// Within `limit` units of the eye, measured to the bound's nearest point.
inline bool Near(const float centre[3], float radius, const float eye[3], float limit) {
	const float dx = centre[0] - eye[0], dy = centre[1] - eye[1], dz = centre[2] - eye[2];
	return std::sqrt(dx * dx + dy * dy + dz * dz) - radius <= limit;
}

// ---- A small remembered set: a handle with the frame it was noted in -----------------------------------------------

// Direct mapped: a handle that shares a slot with a later one is forgotten (it is then looked at again - never wrong,
// only not saved).
template <std::uint32_t kSlots>
class Stamps {
public:
	static_assert((kSlots & (kSlots - 1)) == 0, "a power of two");

	void Note(std::uint32_t handle, std::uint32_t frame) {
		const std::uint32_t slot = Slot(handle);
		handle_[slot] = handle;
		frame_[slot] = frame;
	}

	// Noted within the last `frames` frames (the frame counter may wrap).
	bool Within(std::uint32_t handle, std::uint32_t frame, std::uint32_t frames) const {
		const std::uint32_t slot = Slot(handle);
		return handle != 0 && handle_[slot] == handle && frame - frame_[slot] < frames;
	}

private:
	static std::uint32_t Slot(std::uint32_t handle) { return ((handle >> 3) * 2654435761u >> 12) & (kSlots - 1); }
	std::uint32_t handle_[kSlots] = {};
	std::uint32_t frame_[kSlots] = {};
};

// ---- The walk of a rejected subtree ---------------------------------------------------------------------------------

struct Settings {
	std::uint32_t geometriesAFrame = 8;   // handed to the culling process a frame at most
	std::uint32_t objectsAFrame = 4000;   // looked at by the route's own walks a frame at most
	float distance = 10000.0f;
	std::uint32_t cleanFrames = 240;      // a subtree found without a cold geometry is not walked again for this long
	std::uint32_t holdFrames = 5400;      // a geometry handed over and cold again (never packed or lit, or moving: its bound changes) is left alone for this long
	std::uint32_t depth = 48;
	// A geometry never lit counts as cold too. Off by default: measured 2026-12-03 (run
	// obng-profile-anvil-harbour-sweep/20261203-134230) it never settles - geometry of shaders that set no lit flag and
	// moving geometry stay cold, 30 - 870 were handed over in every five-second window.
	bool unlitIsCold = false;
};

struct Counts {
	std::uint64_t frames = 0;
	std::uint64_t rejectedRoots = 0;   // objects the engine's walk rejected and the route looked below
	std::uint64_t objects = 0;         // looked at by the route's walks
	std::uint64_t pruned = 0;          // subtrees known clean
	std::uint64_t cold = 0;            // cold geometries met (handed over or not)
	std::uint64_t warmed = 0;          // handed to the culling process
	std::uint64_t overBudget = 0;      // cold ones left for a later frame
	std::uint64_t stillCold = 0;       // handed over before and cold again: held
	std::uint64_t cutShort = 0;        // frames whose walks ended at the object budget
	std::uint64_t beyond = 0;          // cold ones beyond the distance
	// Mode 1.
	std::uint64_t verified = 0;
	std::uint64_t mismatches = 0;
};

constexpr std::uint32_t kWarmedAFrameAtMost = 64;

struct State {
	Settings settings;
	Counts counts;
	std::uint32_t frame = 0;
	std::uint32_t objectsThisFrame = 0;
	std::uint32_t warmedThisFrame = 0;
	bool cut = false;
	std::uint32_t warmed[kWarmedAFrameAtMost] = {};  // this frame's, for the occlusion culler's pass-through
	float eye[3] = {};
	Stamps<4096> clean;
	Stamps<8192> tried;

	void NewFrame() {
		++frame;
		++counts.frames;
		counts.cutShort += cut ? 1u : 0u;
		objectsThisFrame = 0;
		warmedThisFrame = 0;
		cut = false;
	}

	// The geometry was handed over this frame: the occlusion culler draws it although it is outside the frustum.
	bool WarmedThisFrame(std::uint32_t geometry) const {
		for (std::uint32_t i = 0; i < warmedThisFrame; ++i) {
			if (warmed[i] == geometry) {
				return true;
			}
		}
		return false;
	}
};

// The port (the game's memory in CullWarm.cpp, a made-up scene in the test):
//   bool AppCulled(object); uint32 OnVisible(object); float Radius(object); void Centre(object, float out[3]);
//   uint32 ChildCount(node); uint32 Child(node, i);
//   bool Skinned(geometry); bool Cold(geometry, unlitIsCold);  // Cold: it has model data and no renderer buffer (or, asked so, was never lit)
//   void Hand(geometry);                                // the geometry's OnVisible with the culling process
template <class Port>
void WarmGeometry(Port& port, std::uint32_t geometry, State* s) {
	if (port.Skinned(geometry) || !port.Cold(geometry, s->settings.unlitIsCold)) {
		return;
	}
	float centre[3];
	port.Centre(geometry, centre);
	if (!Near(centre, port.Radius(geometry), s->eye, s->settings.distance)) {
		++s->counts.beyond;
		return;
	}
	if (s->tried.Within(geometry, s->frame, s->settings.holdFrames)) {
		++s->counts.stillCold;  // handed over and cold again: not counted as cold, or its subtree would be walked for ever
		return;
	}
	++s->counts.cold;
	if (s->warmedThisFrame >= s->settings.geometriesAFrame || s->warmedThisFrame >= kWarmedAFrameAtMost) {
		++s->counts.overBudget;
		return;
	}
	s->warmed[s->warmedThisFrame++] = geometry;
	s->tried.Note(geometry, s->frame);
	++s->counts.warmed;
	port.Hand(geometry);
}

// One object of a rejected subtree, and what is below it.
template <class Port>
void WarmWalk(Port& port, std::uint32_t object, State* s, std::uint32_t depth = 0) {
	if (s->cut || object == 0) {
		return;
	}
	if (s->objectsThisFrame >= s->settings.objectsAFrame || depth > s->settings.depth) {
		s->cut = true;
		return;
	}
	++s->objectsThisFrame;
	++s->counts.objects;
	if (port.AppCulled(object)) {
		return;
	}
	const Kind kind = KindOf(port.OnVisible(object));
	if (kind == Kind::kGeometry) {
		WarmGeometry(port, object, s);
		return;
	}
	if (kind != Kind::kNode || port.Radius(object) == 0.0f) {
		return;  // a class with rules of its own (a switch, a level-of-detail node, a tree), or a node that is not visual
	}
	if (s->clean.Within(object, s->frame, s->settings.cleanFrames)) {
		++s->counts.pruned;
		return;
	}
	const std::uint64_t cold = s->counts.cold;
	const std::uint32_t children = port.ChildCount(object);
	for (std::uint32_t i = 0; i < children && !s->cut; ++i) {
		WarmWalk(port, port.Child(object, i), s, depth + 1);
	}
	if (!s->cut && s->counts.cold == cold) {
		s->clean.Note(object, s->frame);
	}
}

// The engine's walk rejected `object` (it is not app-culled: Cull checked that before the test).
template <class Port>
void WarmRejected(Port& port, std::uint32_t object, State* s) {
	if (s->cut) {
		return;
	}
	++s->counts.rejectedRoots;
	WarmWalk(port, object, s);
}

inline int FormatSummary(const Counts& c, Mode mode, char* out, std::size_t size) {
	const double f = c.frames != 0 ? static_cast<double>(c.frames) : 1.0;
	if (mode == Mode::kVerify) {
		return std::snprintf(out, size, "Route: cull warm (verify) - %llu frames; the frustum test compared with the walk for %llu geometries, %llu mismatches",
		                     static_cast<unsigned long long>(c.frames), static_cast<unsigned long long>(c.verified),
		                     static_cast<unsigned long long>(c.mismatches));
	}
	return std::snprintf(out, size,
	                     "Route: cull warm (on) - %llu frames; a frame: %.1f rejected objects looked below, %.1f objects walked, %.1f subtrees known clean; "
	                     "geometries in the window: %llu warmed, %llu cold left for later, %llu beyond the distance, %llu still cold after their "
	                     "draw (held); %llu frames cut at the object budget",
	                     static_cast<unsigned long long>(c.frames), static_cast<double>(c.rejectedRoots) / f, static_cast<double>(c.objects) / f,
	                     static_cast<double>(c.pruned) / f, static_cast<unsigned long long>(c.warmed), static_cast<unsigned long long>(c.overBudget),
	                     static_cast<unsigned long long>(c.beyond), static_cast<unsigned long long>(c.stillCold), static_cast<unsigned long long>(c.cutShort));
}

}  // namespace obng::plugin::cull_warm
