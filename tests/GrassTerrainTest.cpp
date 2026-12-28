#include <limits>

#include "Check.h"
#include "engine/render/GrassTerrain.h"

namespace {
using namespace obng::engine::render::grass_terrain;

Point Regular(Index block, Index corner) {
	const Index x = (block & 1) * 16 + corner % 17;
	const Index y = (block >> 1) * 16 + corner / 17;
	return {float(x - 16) * 128, float(y - 16) * 128, float(corner + 1000 * block)};
}

bool Grid(Pair cell) {
	// Test from each of the four corners, off the diagonals. The nearest point
	// on a regular grid can be checked independently by rounding each axis.
	const float x0 = float(cell.x) * 4096, y0 = float(cell.y) * 4096;
	for (Index i = 0; i != 1024; ++i) {
		const Index u = i % 32, v = i / 32;
		for (Index q = 0; q != 4; ++q) {
			const float x = q & 1 ? 88.f : 17.f;
			const float y = q & 2 ? 110.f : 33.f;
			const Index block = u / 16 + 2 * (v / 16);
			const Index base = u % 16 + 17 * (v % 16);
			const Index nearest = base + (x > 64) + (y > 64 ? 17 : 0);
			const bool right = (u + v) % 2;
			const bool upper = right ? y > 128 - x : y > x;
			const Index tip = base + (right ? (upper ? 18 : 0) : (upper ? 17 : 1));
			const XY pos{x0 + u * 128 + x, y0 + v * 128 + y};
			Sample s{};
			if (!Resolve(cell, pos, s, Regular) || s.nearest != nearest || s.blockIndex != block ||
			    s.shape != block || s.tile.x != u % 16 || s.tile.y != v % 16 || s.local.x != x ||
			    s.local.y != y || s.right != right || s.upper != upper || s.corners[0] != tip ||
			    s.corners[1] != base + int(right) || s.corners[2] != base + 18 - int(right) ||
			    s.vertex.x != x0 + (u + (x > 64)) * 128 || s.vertex.y != y0 + (v + (y > 64)) * 128 ||
			    s.vertex.z != nearest + 1000 * block || s.cell.x != u * 128 + x ||
			    s.cell.y != v * 128 + y || s.block.x != (u % 16) * 128 + x ||
			    s.block.y != (v % 16) * 128 + y || s.quadrant.x != u / 16 || s.quadrant.y != v / 16)
				return false;
		}
	}
	return true;
}

void Edges() {
	Section("Uncertain points keep the game's coordinate and height queries");
	Sample s{};
	int reads = 0;
	auto read = [&](Index b, Index i) { ++reads; return Regular(b, i); };
	bool refused = true;
	for (const float v : {-1.f, 0.f, 0.99f, 127.f, 128.f, 128.1f, 2048.5f, 4096.f,
	                      std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()}) {
		refused &= !Resolve({}, {v, 7}, s, read) && !Resolve({}, {7, v}, s, read);
	}
	Check(refused && !reads, "outside LAND, seams, cutoffs and nonfinite inputs avoid vertex reads");
	Check(!Resolve({}, {12, 12}, s, read) && !Resolve({}, {160, 96}, s, read) && !reads,
	      "both triangle splits fall back before any read");
	Check(!Resolve({}, {64, 18}, s, read) && !Resolve({}, {64.0001f, 18}, s, read),
	      "nearest ties and uncertain squared distance margins");
	auto deformed = [](Index block, Index corner) {
		auto v = Regular(block, corner);
		if (corner == 1) v.x -= 80;
		return v;
	};
	Check(Resolve({}, {43, 16}, s, deformed) && s.nearest == 1 && s.vertex.x == 48,
	      "nearest vertex follows live geometry");
	Check(!Resolve({}, {43, 16}, s, [](Index, Index) { return Point{0, 0, 0}; }),
	      "implausible vertex distance");
}

void Eligibility() {
	Section("Same loaded exterior LAND and supported floating point state");
	const Pair cell{-13, 21};
	for (unsigned i = 0; i <= 7; ++i) {
		Check(SameLand(42, 42, cell, cell, 0, 0, i) == (i >= 2 && i <= 6), "cell state");
	}
	Check(!SameLand(0, 0, cell, cell, 0, 0, 4) && !SameLand(42, 77, cell, cell, 0, 0, 4) &&
	      !SameLand(42, 42, cell, {-12, 21}, 0, 0, 4) && !SameLand(42, 42, cell, {-13, 22}, 0, 0, 4) &&
	      !SameLand(42, 42, cell, cell, 0x400, 0, 4) && !SameLand(42, 42, cell, cell, 0, 1, 4),
	      "miss, changed LAND, wrong cell, excluded form or interior");
	Check(Supported(cell, 0x007f, 0x1f80) && !Supported(cell, 0x087f, 0x1f80) &&
	      !Supported(cell, 0x007e, 0x1f80) && !Supported(cell, 0x007f, 0x3f80) &&
	      !Supported(cell, 0x007f, 0x1f00) && !Supported({4096, 0}, 0x007f, 0x1f80) &&
	      !Supported({0, -4097}, 0x007f, 0x1f80), "precision limits, rounding and exception masks");
}
}  // namespace

int main() {
	Check(Grid({-13, 21}) && Grid({1, -3}) && Grid({-4096, 4095}), "all quadrants and tile orientations");
	Edges();
	Eligibility();
	return Failures();
}
