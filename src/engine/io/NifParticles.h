#pragma once
#include "NifReader.h"

// Particle systems and the ragdolls of creatures, read only for their length and their
// references. Layouts follow niftools/nifxml for 20.0.0.4 and 20.0.0.5, as in NifAnimation.h.
// The engine keeps hold of these blocks and their neighbours, so a model with one of them
// counts as living: nothing but the order of its triangles may change.
namespace obng::engine::nif::particles {

inline void Data(Reader& r, Text t) {
	Geometry g;
	g.Base(r);
	auto each = [&](unsigned width) { if (r.Flag()) r.Take(static_cast<std::size_t>(g.count) * width); };
	each(4);
	r.Short();
	each(4);
	each(16);
	each(4);
	each(12);
	r.Take(static_cast<std::size_t>(g.count) * 28);
	each(4);
	r.Take(4);
	if (t != "NiMeshPSysData") return;
	r.Take(5);
	r.Array(4);
	r.Ref();
}

inline void Emitter(Reader& r, Text t) {
	r.Take(56);
	if (t == "NiPSysMeshEmitter") {
		r.Refs();
		r.Take(20);
		return;
	}
	r.Ref();
	if (t == "NiPSysBoxEmitter") r.Take(12);
	else if (t == "NiPSysCylinderEmitter") r.Take(8);
	else if (t == "NiPSysSphereEmitter") r.Take(4);
	else throw Rejected{"unsupported-particles"};
}

inline void Modifier(Reader& r, Text t) {
	r.String();
	r.Word();
	r.Ref();
	r.Flag();
	if (t.ends_with("Emitter")) Emitter(r, t);
	else if (t == "NiPSysAgeDeathModifier") { r.Flag(); r.Ref(); }
	else if (t == "NiPSysBoundUpdateModifier") r.Short();
	else if (t == "NiPSysSpawnModifier") r.Take(26);
	else if (t == "NiPSysColorModifier" || t == "NiPSysColliderManager") r.Ref();
	else if (t == "NiPSysGrowFadeModifier") r.Take(12);
	else if (t == "NiPSysRotationModifier") r.Take(30);
	else if (t == "NiPSysGravityModifier") { r.Ref(); r.Take(32); }
	else if (t == "NiPSysBombModifier") { r.Ref(); r.Take(28); }
	else if (t == "NiPSysVortexFieldModifier") { r.Ref(); r.Take(25); }
	else if (t == "NiPSysDragModifier") { r.Ref(); r.Take(24); }
	else if (t == "NiPSysMeshUpdateModifier") r.Refs();
	else Require(t == "NiPSysPositionModifier", "unsupported-particles");
}

inline void Collider(Reader& r, Text t) {
	r.Take(6);
	for (int i = 0; i < 4; ++i) r.Ref();
	if (t == "NiPSysSphericalCollider") r.Take(4);
	else if (t == "NiPSysPlanarCollider") r.Take(32);
	else throw Rejected{"unsupported-particles"};
}

inline void Controller(Reader& r, Text t) {
	r.Ref();
	r.Take(18);
	r.Ref();
	if (t == "bhkBlendController") r.Word();
	else if (t == "NiBSBoneLODController") {
		r.Word();
		const auto n = r.Word();
		r.Word();
		Require(n <= 256, "bone-levels");
		for (unsigned i = 0; i < n; ++i) r.Refs();
	} else if (t != "NiPSysUpdateCtlr" && t != "NiPSysResetOnLoopCtlr") {
		// Its interpolator and the modifier it drives; an emitter has a second one.
		r.Ref();
		r.String();
		if (t == "NiPSysEmitterCtlr") r.Ref();
	}
}

// The numbers of a joint of the kind the malleable constraint names.
inline void Joint(Reader& r, unsigned kind) {
	const unsigned size = kind == 1 ? 80 : kind == 2 ? 124 : kind == 6 ? 140 : kind == 7 ? 120 : kind == 8 ? 36 : 0;
	Require(size, "unsupported-joint");
	r.Take(size);
}

inline void Constraint(Reader& r, Text t) {
	r.Refs();
	r.Word();
	if (t == "bhkHingeConstraint") Joint(r, 1);
	else if (t == "bhkPrismaticConstraint") Joint(r, 6);
	else if (t == "bhkStiffSpringConstraint") Joint(r, 8);
	else {
		const auto kind = r.Word();
		r.Refs();
		r.Word();
		Joint(r, kind);
		r.Take(8);
	}
}

// Whether the block is one of these. Then it has been read.
inline bool Read(Reader& r, Block& b) {
	const auto t = b.type;
	if (t == "NiParticleSystem" || t == "NiMeshParticleSystem") {
		Placed(r, b);
		r.Ref();
		r.Ref();
		Require(!r.Flag(), "skin-or-shader");
		r.Flag();
		r.Refs();
	} else if (t == "NiPSysData" || t == "NiMeshPSysData") Data(r, t);
	else if (t == "bhkBlendController" || t == "NiBSBoneLODController" || (t.starts_with("NiPSys") && t.ends_with("Ctlr")))
		Controller(r, t);
	else if (t.starts_with("NiPSys") && t.ends_with("Collider")) Collider(r, t);
	else if (t.starts_with("NiPSys")) Modifier(r, t);
	else if (t == "bhkBlendCollisionObject" || t == "bhkSPCollisionObject") {
		r.Ref();
		r.Short();
		r.Ref();
		if (t == "bhkBlendCollisionObject") r.Take(8);
	} else if (t == "bhkSimpleShapePhantom") { r.Ref(); r.Take(96); }
	else if (t == "bhkHingeConstraint" || t == "bhkPrismaticConstraint" || t == "bhkStiffSpringConstraint" ||
	         t == "bhkMalleableConstraint") Constraint(r, t);
	else if (t == "NiDirectionalLight" || t == "NiAmbientLight") {
		Placed(r, b);
		r.Flag();
		r.Refs();
		r.Take(40);
	} else if (t == "NiBillboardNode") {
		Placed(r, b);
		b.children = r.Refs();
		r.Refs();
		r.Short();
	} else return false;
	return r.live = true;
}
}  // namespace obng::engine::nif::particles
