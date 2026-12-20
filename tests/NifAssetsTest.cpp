#include "Check.h"
#include "engine/io/NifCopy.h"

#include <string>
#include <cstring>

namespace {
using namespace obng::engine::nif;

struct Fixture {
	Bytes bytes;
	void u8(unsigned x) { bytes.push_back(static_cast<unsigned char>(x)); }
	void u16(unsigned x) { u8(x); u8(x >> 8); }
	void u32(unsigned x) { u16(x); u16(x >> 16); }
	void text(std::string s) { u32(static_cast<unsigned>(s.size())); bytes.insert(bytes.end(), s.begin(), s.end()); }
	void net(std::string s) { text(s); u32(0); u32(~0u); }
	void av(std::string s, bool property, bool tangent = false) {
		text(s); u32(tangent); if (tangent) u32(6);
		u32(None); u16(14);
		for (int i = 0; i < 13; ++i) u32(i == 3 || i == 7 || i == 11 || i == 12 ? 0x3f800000 : 0);
		u32(property); if (property) u32(5);
		u32(~0u);
	}
	void shape(unsigned data, bool skinned, bool tangent = false) {
		av("Stone", true, tangent);
		u32(data); u32(skinned ? 0 : ~0u); u8(0);
	}
	void mesh(bool seam, bool broken) {
		u32(0); u16(4); u8(0); u8(0); u8(1);
		for (int i = 0; i < 4; ++i) {
			u32(i == 1 ? 0x3f800000 : 0); u32(i == 2 ? 0x3f800000 : 0); u32(0);
		}
		u16(1); u8(0);
		u32(0); u32(0); u32(0); u32(0x40000000);
		u8(0);
		for (int i = 0; i < 4; ++i) { u32(i == 3 && seam ? 0x3f800000 : 0); u32(0); }
		u16(0x4000); u32(~0u); u16(2);
		u32(6); u8(1);
		for (unsigned i : {0u, 1u, 2u, 2u, 1u, broken ? 4u : 3u}) u16(i);
		u16(0);
	}
};

Bytes Scene(bool seam = false, bool broken = false, bool skinned = false, unsigned tangent = 0) {
	Fixture f;
	std::string signature = "Gamebryo File Format, Version 20.0.0.5\n";
	f.bytes.assign(signature.begin(), signature.end());
	f.u32(0x14000005); f.u8(1); f.u32(11); f.u32(tangent ? 7 : 6); f.u32(11);
	for (int i = 0; i < 3; ++i) { f.u8(1); f.u8(0); }
	f.u16(tangent ? 5 : 4);
	for (auto type : {"NiNode", "NiTriShape", "NiTriShapeData", "NiMaterialProperty"}) f.text(type);
	if (tangent) f.text("NiBinaryExtraData");
	for (unsigned i : {0, 1, 2, 1, 2, 3}) f.u16(i);
	if (tangent) f.u16(4);
	f.u32(0); f.av("Root", false); f.u32(2); f.u32(1); f.u32(3); f.u32(0);
	f.shape(2, skinned, tangent != 0); f.mesh(seam, broken);
	f.shape(4, false, tangent == 3); f.mesh(false, false);
	f.net("Stone"); for (int i = 0; i < 14; ++i) f.u32(0x3f800000);
	if (tangent) {
		f.text(std::string(Tangent)); f.u32(96);
		for (unsigned i = 0; i < 24; ++i) f.u32(i == 21 && tangent == 2 ? 0x3f800000 : 0);
	}
	f.u32(1); f.u32(0);
	return f.bytes;
}
}  // namespace

int main() {
	auto tangent = Scene(false, false, false, 1);
	auto resultCopy = Compact(tangent);
	Check(resultCopy.size() + 64 == tangent.size() && Inspect(resultCopy).vertices == 6, "compact both external tangent streams");
	Check(Compact(Scene(false, false, false, 2)).size() + 20 == tangent.size(), "binormal seam retained");
	Check(Compact(Scene(false, false, false, 3)).empty(), "shared tangent blocks left intact");
	Geometry strips;
	strips.strips = {3, 4};
	strips.indices = {0, 1, 2, 3, 1, 2, 0};
	Remap map{{0, 1, 2}, {0, 1, 2, 0}};
	Check(SafeRemap(strips, map), "neighboring strips are independent");
	strips.indices[5] = 0;
	Check(!SafeRemap(strips, map), "strip winding cannot collapse into a connector");
	Fixture legacy;
	legacy.mesh(false, false);
	const auto flagOffset = 9 + 12 * 4;
	legacy.bytes[flagOffset] = 0xc1;
	legacy.bytes[flagOffset + 1] = 0x11;
	Reader reader{legacy.bytes};
	try {
		Geometry g;
		g.Read(reader, false);
		Check(reader.pos == legacy.bytes.size() && g.streams.size() == 2, "one UV set and no normals despite legacy flags");
	} catch (Rejected) { Check(false, "legacy flags"); }
	auto source = Scene();
	auto copy = source;
	const auto changed = Compact(source);
	Check(changed.size() + 40 == source.size() && source == copy, "only the two duplicate positions and UVs removed");
	const auto checked = Inspect(changed);
	Check(checked.valid && checked.vertices == 6 && !checked.duplicates, "compacted geometry is valid");
	Check(Compact(changed).empty(), "compaction is idempotent");
	Check(Compact(Scene(true)).size() + 20 == source.size(), "UV seam protected during remap");
	Check(Compact(Scene(false, true)).empty() && Compact(Scene(false, false, true)).empty(), "malformed and animated copies refused");
	if (checked.valid) {
		SceneData before(source), after(changed);
		Check(Equivalent(before, after), "identical per-corner values");
		auto corrupt = changed;
		corrupt[after.blocks[2].geo.countAt + 5] ^= 1;
		Check(!Equivalent(before, SceneData(corrupt)), "detect a changed vertex");
		corrupt = changed;
		corrupt[after.blocks[2].geo.indexAt] = 1;
		Check(!Equivalent(before, SceneData(corrupt)), "detect a changed triangle");
	}
	auto separate = source;
	SceneData org(source);
	auto start = org.blocks[2].geo.countAt;
	separate[start + 5 + 48 + 1] = 0x80;
	separate[org.blocks[2].geo.indexAt - 12] = 0;
	Check(Inspect(separate).valid && !Inspect(separate).drawCandidates, "consistency and channel bits are independent");
	auto degenerate = source;
	degenerate[org.blocks[2].geo.indexAt + 6] = 0;
	Check(Compact(degenerate).size() + 20 == source.size(), "a weld cannot introduce a degenerate triangle");
	const auto result = Inspect(source);
	Check(source == copy && result.valid && result.vertices == 8 && result.duplicates == 2, "byte-exact duplicates in two static shapes");
	Check(result.drawCandidates == 1 && result.shapes == 2, "one compatible sibling pair");
	Check(Inspect(Scene(true)).duplicates == 1, "UV seam retained");
	Check(!Inspect(Scene(false, true)).valid, "out-of-range triangles rejected");
	Check(!Inspect(Scene(false, false, true)).valid, "invalid skin reference never optimized");
	bool refused = true;
	for (std::size_t n = 0; n < source.size(); ++n) refused &= !Inspect(View(source).first(n)).valid;
	Check(refused, "every truncated input refused");
	source.push_back(1);
	Check(!Inspect(source).valid, "unknown trailer refused");
	source[0] = 0;
	Check(!Inspect(source).valid, "invalid signature");
	return Failures();
}
