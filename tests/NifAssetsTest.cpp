#include "Check.h"
#include "engine/io/NifCopy.h"

#include "NifFixture.h"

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
