#pragma once
#include "NifReader.h"

// The controllers and keys of Oblivion's animated models, read only for their length and
// their references. Layouts follow niftools/nifxml for 20.0.0.4 and 20.0.0.5. A wrong one
// cannot pass: the file has to end exactly at its footer.
namespace obng::engine::nif::animation {

inline void Keys(Reader& r, unsigned value) {
	const auto n = r.Word();
	if (!n) return;
	const auto kind = r.Word();
	Require(kind == 1 || kind == 2 || kind == 3 || kind == 5, "key-type");
	const auto width = 4 + value * (kind == 2 ? 3 : 1) + (kind == 3 ? 12 : 0);
	Require(n <= (r.input.size() - r.pos) / width, "keys");
	r.Take(static_cast<std::size_t>(n) * width);
}

inline void Transforms(Reader& r) {
	if (const auto n = r.Word()) {
		const auto kind = r.Word();
		if (kind == 4) {
			for (int axis = 0; axis < 3; ++axis) Keys(r, 4);
		} else {
			Require(kind == 1 || kind == 2 || kind == 3 || kind == 5, "key-type");
			const auto width = kind == 3 ? 32u : 20u;
			Require(n <= (r.input.size() - r.pos) / width, "keys");
			r.Take(static_cast<std::size_t>(n) * width);
		}
	}
	Keys(r, 12);
	Keys(r, 4);
}

inline void Morphs(Reader& r) {
	const auto n = r.Word(), vertices = r.Word();
	Require(vertices <= 65535 && n <= 65536, "morphs");
	r.Flag();
	for (unsigned i = 0; i < n; ++i) { r.String(); r.Take(12 * static_cast<std::size_t>(vertices)); }
}

inline void Sequence(Reader& r, Block& b) {
	b.name = r.String();
	const auto n = r.Word();
	r.Word();
	Require(n <= 65536, "sequence");
	for (unsigned i = 0; i < n; ++i) { r.Ref(); r.Ref(); r.Byte(); r.Ref(); r.Take(20); }
	r.Take(4);
	r.Ref();
	r.Take(16);
	r.Ref();
	r.String();
	r.Ref();
}

inline void Controller(Reader& r, Text t) {
	r.Ref();
	r.Take(18);
	r.Ref();
	if (t == "NiMultiTargetTransformController") {
		for (auto n = r.Short(); n--;) r.Ref();
	} else if (t == "NiControllerManager") {
		r.Flag();
		r.Refs();
		r.Ref();
	} else if (t == "NiGeomMorpherController") {
		r.Short();
		r.Ref();
		r.Byte();
		r.Refs();
		r.Array(4);
	} else {
		r.Ref();
		if (t == "NiMaterialColorController") r.Short();
		else if (t == "NiTextureTransformController") { r.Flag(); r.Take(8); }
		else if (t == "NiFlipController") { r.Word(); r.Refs(); }
		else Require(t == "NiVisController" || t == "NiTransformController" || t == "NiAlphaController", "unsupported-controller");
	}
}

inline void Interpolator(Reader& r, Text t) {
	if (t.starts_with("NiBlend")) {
		// Managed by a NiControllerManager, it holds no interpolators of its own.
		Require(r.Byte() & 1, "blend");
		r.Take(5);
		if (t == "NiBlendBoolInterpolator") r.Byte();
		else if (t == "NiBlendFloatInterpolator") r.Take(4);
		else if (t == "NiBlendPoint3Interpolator") r.Take(12);
		else Require(t == "NiBlendTransformInterpolator", "unsupported-interpolator");
		return;
	}
	if (t == "NiTransformInterpolator") r.Take(32);
	else if (t == "NiFloatInterpolator") r.Take(4);
	else if (t == "NiBoolInterpolator" || t == "NiBoolTimelineInterpolator") r.Byte();
	else if (t == "NiPoint3Interpolator") r.Take(12);
	else throw Rejected{"unsupported-interpolator"};
	r.Ref();
}

// Whether the block is one of these. Then it has been read.
inline bool Read(Reader& r, Block& b) {
	const auto t = b.type;
	if (t.find("PSys") != Text::npos) return false;
	if (t == "NiControllerSequence") Sequence(r, b);
	else if (t.ends_with("Controller") || t == "NiControllerManager") Controller(r, t);
	else if (t.ends_with("Interpolator")) Interpolator(r, t);
	else if (t == "NiTransformData" || t == "NiKeyframeData") Transforms(r);
	else if (t == "NiFloatData") Keys(r, 4);
	else if (t == "NiPosData") Keys(r, 12);
	else if (t == "NiBoolData") Keys(r, 1);
	else if (t == "NiColorData") Keys(r, 16);
	else if (t == "NiMorphData") Morphs(r);
	else if (t == "NiStringPalette") { r.Take(r.Word()); r.Word(); }
	else if (t == "NiTextKeyExtraData") {
		b.name = r.String();
		for (auto n = r.Word(); n--;) { r.Take(4); r.String(); }
	} else if (t == "NiDefaultAVObjectPalette") {
		r.Ref();
		for (auto n = r.Word(); n--;) { r.String(); r.Ref(); }
	} else return false;
	return true;
}
}  // namespace obng::engine::nif::animation
