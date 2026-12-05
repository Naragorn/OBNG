#pragma once

// The [Route] switches: an entry whose rebuild passed its in-game gate can be
// routed - the game runs OBNG's rebuild there instead of the original - so
// its cost can be measured against the original's. Read in Plugin.cpp,
// decided in PluginEntry.cpp (Load), the routes themselves in
// RouteRangeWalk.cpp. No Windows or engine dependency: PluginEntryTest
// includes this.

#include "Types.h"

namespace obng::plugin {

// The range walk's route is one detour: the walk's entry 0x007D59E0.
// AddGeometry 0x007D5790 stays unpatched; the route calls it directly.
constexpr UInt32 kRouteRangeWalkDetours = 1;
// The stereo draw's route is four: DrawPrimitive 0x007672F0,
// DrawSkinnedPrimitive 0x00767520 and the renderer's two direct draw entries
// DrawShapeDirect 0x007694F0 and DrawTriStripsDirect 0x00769700
// (RouteStereoDraw.cpp).
constexpr UInt32 kRouteStereoDrawDetours = 4;
// The occlusion culler's are three: the accumulator's finish 0x007AE070,
// DrawRenderPass 0x007A9820 (the pass record, before its light constants)
// and Do_RenderShape 0x007693E0 (OcclusionCull.cpp); the direct entries are
// the stereo route's, which asks the culler. It needs the route (its eye
// data).
constexpr UInt32 kRouteOcclusionCullDetours = 3;
// The CRT square root's dispatch is one: _CIsqrt's entry 0x00982C30
// (FastSqrt.cpp, FastSqrtLogic.h).
constexpr UInt32 kRouteSqrtDetours = 1;
// The actors' skeleton update is one: NiAVObject::Update's entry 0x00707370
// (FastSceneUpdate.cpp, src/engine/scene/SceneUpdateLogic.h).
constexpr UInt32 kRouteActorUpdateDetours = 1;
// The actors' batch is two: the loop over the high actors 0x00677EC0 and
// ActorAnimData::ApplyAnimData 0x00471F20 (ActorBatch.cpp).
constexpr UInt32 kRouteActorBatchDetours = 2;

// [Route] StereoEyes: 1 is the 1:1 gate (the rebuild's port calls are the
// original's), 2 the double draw (StereoDraw.h). Anything else is unknown
// and read as 1, said in the log.
constexpr UInt8 StereoEyesFromIni(int value, bool* known) {
	*known = value == 1 || value == 2;
	return *known ? static_cast<UInt8>(value) : UInt8{1};
}

// [Route] StereoReapply: what the eye switch re-applies for the second eye.
// slot14 = the shader's slot 14 again (SetupShaderPrograms whole: the
// program bind, both maps, the palettes); view = the rebuilt ApplyConstants
// with the view filter on the vertex map only (ConstantReapply.h); none = no
// constants at all (the rows, the VIEW transform and the viewport only: a
// measurement of the switch's floor, the picture wrong). Anything else is
// unknown and read as view, said in the log.
enum class StereoReapply : UInt8 {
	kSlot14,
	kView,
	kNone,
};

inline StereoReapply StereoReapplyFromIni(const char* value, bool* known) {
	auto equals = [value](const char* word) {
		const char* a = value;
		const char* b = word;
		while (*a != '\0' && *b != '\0' && *a == *b) {
			++a;
			++b;
		}
		return *a == '\0' && *b == '\0';
	};
	if (equals("slot14")) {
		*known = true;
		return StereoReapply::kSlot14;
	}
	if (equals("none")) {
		*known = true;
		return StereoReapply::kNone;
	}
	*known = equals("view");
	return StereoReapply::kView;
}

constexpr const char* StereoReapplyName(StereoReapply r) {
	return r == StereoReapply::kSlot14 ? "slot14" : r == StereoReapply::kNone ? "none" : "view";
}

struct RouteSettings {
	bool rangeWalk = false;   // ShadowSceneLight::CollectGeometryInRange 0x007D59E0 runs BatchedWalk; off in play
	bool stereoDraw = false;  // the two draw functions run OBNG's rebuilds (RouteStereoDraw.cpp); off in play
	UInt8 stereoEyes = 1;     // the eyes the stereo draw may serve (1 or 2); two need eye data (StereoEyesApi.h)
	bool stereoTestOneEye = false;  // a measurement only: the second eye's switch and device draws left out (SecondEyeSkipLogic.h)
	float stereoTestEyeShift = 0.0f;  // the plugin's own eye data: the viewport split in halves, eye 1 this many
	                                  // game units along the camera's right axis (StereoEyeSwitchLogic.h); 0 = off
	StereoReapply stereoReapply = StereoReapply::kView;  // the second eye's constants re-apply
	bool stereoRestoreDirect = true;  // [Route] StereoRestoreDirect: the direct entries re-apply the first eye's view constants after the second eye's draw; 0 for the comparison
	bool stereoParticles = true;  // [Route] StereoParticles: the particle renderer's device call (0x007667F6) runs through the eye plan; 0 leaves the game's call, particles in the first eye only
	bool stereoDrawTimer = false;      // [Route] StereoDrawTimer: the whole draw's device calls timed and logged a summary window; a measurement
	bool stereoCarryConstants = true;  // [Route] StereoCarryConstants: the second eye also gets the view-dependent registers an earlier setup left on the device (the terrain's later texture passes draw with the first pass's ModelViewProj), and the switch back restores every changed register by value (StereoEyeSwitchLogic.h RegisterPairs); 0 for the comparison
	bool stereoTraceConstants = false;  // [Route] StereoTraceConstants: in every sixteenth single-pass frame the device's vertex registers are read back around each routed draw's eye switch, and a line per shader class and pass says which registers the second eye's draw has of its own (EyeConstantsTraceLogic.h); off in play
	int stereoTwin = 0;  // [Route] StereoTwin: the second eye through a twin program - 0 off, 1 check, 2 on, 3 clone (StereoTwin.h); off in play until measured
	bool stereoFollowers = true;  // [Route] StereoFollowers: geometry below the camera-following roots (the sky) gets the second eye's viewport without the view shift; 0 for the comparison
	bool occlusionCull = false;   // [Route] OcclusionCull: geometries hidden in both eyes by a query of the last frames are not drawn (OcclusionCull.cpp, OcclusionCullLogic.h); needs stereoDraw; off in play until measured
	UInt32 occlusionCullMaxAge = 2;     // [Route] OcclusionCullMaxAge: frames a hidden verdict is acted on (1..8)
	int occlusionCullAct = 1;  // [Route] OcclusionCullAct: the verdicts are 1 acted on, 0 only tested (every draw drawn), 2 acted on in every second summary window - the eye pass's time without and with the skips (OcclusionCullLogic.h ActRule)
	int occlusionCullLod = 0;  // [Route] OcclusionCullLod: the far LOD is 0 never left out, 1 left out like the rest, 2 drawn and counted (OcclusionCullGuardLogic.h)
	int occlusionCullQuick = 1;  // [Route] OcclusionCullQuick: a draw with a visible verdict and no test due is decided without its rectangles - 0 off, 1 on, 2 checked against the full decision, 3 on in every second summary window (OcclusionCullQuickLogic.h)
	int occlusionCullStandDown = 0;  // [Route] OcclusionCullStandDown: the culler rests while its skips save less than it costs - 0 off, 1 on, 2 judged and counted only (OcclusionCullStandDownLogic.h)
	bool occlusionCullBeforeBlendAlternate = false;  // [Route] OcclusionCullBeforeBlendAlternate: modes 1 and 2 take turns window by window
	bool occlusionCullWindSeeThrough = false;  // [Route] OcclusionCullWindSeeThrough: the trees' leaves and fronds see-through for the tests too (mode 2; OcclusionCullSeeThroughLogic.h)
	int occlusionCullBeforeBlend = 1;  // [Route] OcclusionCullBeforeBlend: 0 the tests at the finish's end, 1 before the first blended record, 2 see-through rectangles (OcclusionCullSeeThroughLogic.h)
	UInt32 occlusionCullVisibleEvery = 1;  // [Route] OcclusionCullVisibleEvery: a draw found visible is tested again in one frame of this many (1 = every frame, 1..16; OcclusionCullLogic.h TestDue)
	bool occlusionCullVisibleAlternate = false;  // [Route] OcclusionCullVisibleAlternate: the lower test rate only in every second summary window (a measurement)
	UInt32 occlusionCullMargin = 2;     // [Route] OcclusionCullMargin: pixels the test rectangles grow on every side (0..64)
	float occlusionCullMaxMove = 100.0f;  // [Route] OcclusionCullMaxMove: the camera moved further since the verdict: drawn
	float occlusionCullMaxTurn = 10.0f;   // [Route] OcclusionCullMaxTurn: the camera turned further (degrees): drawn
	bool occlusionCullNodes = false;      // [Route] OcclusionCullNodes: a scene node whose draws were all hidden is tested by its own bound and, hidden, not visited by the cull walk (two more detours); off until measured
	bool occlusionCullPopProbeOccluders = false;  // [Route] OcclusionCullPopProbeOccluders: with the pop probe, the draws of the first passes after a change kept, and each blip seen while left out named with the draws that stood in front of it (OcclusionCullOccluderLogLogic.h); a diagnostic
	UInt32 occlusionCullPopProbeTrace = 0;  // [Route] OcclusionCullPopProbeTrace: with the pop probe, the first this many passes after each cell change traced as OcclusionCullTrace traces (4 windows a session); 0 off; a diagnostic
	UInt32 occlusionCullPopProbe = 0;     // [Route] OcclusionCullPopProbe: the passes after a cell change watched for blips (drawn, left out, drawn again) and the far LOD's gap, this many blips named; 0 off; a measurement (OcclusionCullPopProbeLogic.h)
	UInt32 occlusionCullNodeLog = 0;      // [Route] OcclusionCullNodeLog: the first this many nodes left out are logged by name, parents and children; a measurement
	bool occlusionCullEyeTarget = true;    // [Route] OcclusionCullEyeTarget: with eye data a pass is an eye pass only when its render target holds both eyes' ports (the water's reflection is none); 0 is the earlier behaviour, for the comparison
	bool occlusionCullDriverLog = false;   // [Route] OcclusionCullDriverLog: the driver's calls of a summary window apart by caller, culling process and render target (time, visits, nodes left out); a measurement
	bool occlusionCullStats = false;      // [Route] OcclusionCullStats: every eighth eye pass's draws counted by shared mesh and by hidden parent node (DrawGroupLogic.h); a measurement
	bool occlusionCullFlat = false;       // [Route] OcclusionCullFlat: without the route's eye data the culler runs with the one camera of the flat game (the render target as the port); not for OBVR's dual pass
	UInt32 occlusionCullTrace = 0;        // [Route] OcclusionCullTrace: eye passes to log in detail (camera, surfaces, control rectangles, first tests); 0 off
	float occlusionCullTraceDepth = -1.0f;  // [Route] OcclusionCullTraceDepth: >= 0 puts a traced test's second query at this depth instead of the bound's far one
	bool volatilePack = false;  // [Route] VolatilePack: a volatile geometry (a named NPC's head) with unchanged positions and normals is not packed again (FastVolatilePack.cpp); off until measured
	bool gridUpdate = false;   // [Route] GridUpdate: the cells' selected update (0x007073A0 called by TESObjectCELL::UpdateSelectedNodes 0x004D4970) runs the flat selected run (FastSceneUpdate.cpp); off until measured
	bool constantArrange = false;  // [Route] ConstantArrange: the constant map's entry arranging 0x009A97B0 left out when nothing is to swap (FastConstantArrange.cpp); off until its gate is clean
	bool actorBatch = false;   // [Route] ActorBatch: inside the frame's loop over the high actors 0x00677EC0 ApplyAnimData's update is noted and run after the loop (ActorBatch.cpp); needs ActorUpdate; off until measured
	bool actorUnusedBones = false;  // [Route] ActorUnusedBones: in the actors' route the bones nothing hangs on are left out (SceneUpdateLogic.h UnusedBones; the names from OBNG-unused-bones.txt); needs actorUpdate
	bool unusedBonesProbe = false;  // [Probe] UnusedBones: the same bones counted, with their controllers' classes, and nothing left out; a measurement
	UInt32 actorFarEvery = 1;       // [Route] ActorFarEvery: an actor farther from the player than actorFarDistance gets its skeleton update on every n-th call only (ActorFarRateLogic.h); 1 = off; needs actorUpdate
	float actorFarDistance = 6000.0f;  // [Route] ActorFarDistance, game units
	bool actorFarAlternate = false;  // [Route] ActorFarAlternate: the lower rate only in every second summary window, for measuring it inside one run
	bool collisionWrites = false;  // [Probe] CollisionWrites: in the actors' route every collision object's update is checked for writing its own node (ProbeLogic.h CollisionWrites); a measurement
	bool actorBatchAlternate = false;  // [Route] ActorBatchAlternate: the batch in every second summary window only (the frame timed with and without it in one run)
	bool actorBatchProcessGone = true;  // [Route] ActorBatchProcessGone: everything noted is run before a high process is destroyed inside the loop (0 only to show the defect it closes)
	bool actorBatchTicks = false;  // [Route] ActorBatchTicks: the batched loops' clock readings logged, for cutting a sampler capture by them
	bool actorUpdate = false;  // [Route] ActorUpdate: the call from ApplyAnimData 0x00471F20 runs the flat subtree update - the same transforms and bounds bit for bit without the recursion's virtual calls (FastSceneUpdate.cpp); off until measured
	bool sqrt = false;  // [Route] Sqrt: _CIsqrt 0x00982C30 runs the generated dispatch - FSQRT without the CRT's exception path for the common case (FastSqrt.cpp); off until measured

	UInt32 Asked() const {
		return (rangeWalk ? kRouteRangeWalkDetours : 0u) + (stereoDraw ? kRouteStereoDrawDetours : 0u) +
		       (stereoDraw && occlusionCull ? kRouteOcclusionCullDetours : 0u) + (sqrt ? kRouteSqrtDetours : 0u) +
		       (actorUpdate ? kRouteActorUpdateDetours : 0u) + (gridUpdate ? 1u : 0u) + (volatilePack ? 2u : 0u) + (actorBatch ? kRouteActorBatchDetours : 0u);
	}
};

// Who takes the entry 0x007D59E0. The shadow and the route patch the same
// entry, so at most one of them can; when both are asked the shadow wins: a
// route taken without a clean shadow run makes nothing safer, a shadow run
// with the route asked still produces the comparison the route rests on.
enum class RangeWalkMode : UInt8 {
	Off,     // the game's own entry
	Shadow,  // ShadowRangeWalk.cpp: the original runs, BatchedWalk compared
	Route,   // RouteRangeWalk.cpp: BatchedWalk runs instead of the original
};

constexpr RangeWalkMode SelectRangeWalkMode(bool shadowAsked, bool routeAsked) {
	if (shadowAsked) {
		return RangeWalkMode::Shadow;
	}
	return routeAsked ? RangeWalkMode::Route : RangeWalkMode::Off;
}

// The route was asked but the shadow took the entry: Load logs it as skipped.
constexpr bool RouteSkippedForShadow(bool shadowAsked, bool routeAsked) {
	return routeAsked && SelectRangeWalkMode(shadowAsked, routeAsked) != RangeWalkMode::Route;
}

}  // namespace obng::plugin
