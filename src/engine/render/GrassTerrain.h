#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace obng::engine::render::grass_terrain {

using Index = std::int32_t;
struct XY { float x, y; };
struct Point { float x, y, z; };
struct Pair { Index x, y; };

// Value fields of a LAND query. 0x004C3030 stores 78 bytes, leaving two padding bytes alone.
struct Sample {
	XY cell, block;
	Pair quadrant;
	Index blockIndex;
	XY local;
	Pair tile;
	Index shape;
	Point vertex;
	Index nearest, corners[3];
	std::uint8_t right, upper;
};
static_assert(sizeof(Sample) == 80 && offsetof(Sample, blockIndex) == 0x18);
static_assert(offsetof(Sample, local) == 0x1c && offsetof(Sample, vertex) == 0x30);
static_assert(offsetof(Sample, corners) == 0x40 && offsetof(Sample, upper) == 0x4d);
constexpr std::size_t kWritten = offsetof(Sample, upper) + 1;

// All four quadrants of every LAND share the same 17 by 17 topology. Prepare both
// triangles of every tile before the game starts. No vertex or engine object is cached.
struct Tile {
	std::uint16_t tips[2], diagonal[2];
};
constexpr auto Prepare() {
	std::array<Tile, 256> table{};
	for (unsigned i = 0; i < table.size(); ++i) {
		const unsigned row = i / 16, col = i % 16;
		const auto sw = static_cast<std::uint16_t>(17 * row + col);
		const auto se = static_cast<std::uint16_t>(sw + 1);
		const auto nw = static_cast<std::uint16_t>(sw + 17);
		const auto ne = static_cast<std::uint16_t>(sw + 18);
		table[i] = ((row ^ col) & 1) ? Tile{{sw, ne}, {se, nw}} : Tile{{se, nw}, {sw, ne}};
	}
	return table;
}
inline constexpr auto kTiles = Prepare();

inline bool Supported(Pair cell, std::uint16_t x87, std::uint32_t mxcsr) {
	// Limit world offsets to exactly representable integers. The SSE and x87 rounding
	// modes must both be nearest. Leave unmasked exceptions to the engine.
	return cell.x >= -4096 && cell.x < 4096 && cell.y >= -4096 && cell.y < 4096 &&
	       (x87 & 0x0c3f) == 0x003f && (mxcsr & 0x7f80) == 0x1f80;
}

inline bool Interior(float offset) {
	// Leave both sides of each 128-unit edge to the original, including its
	// truncation to the preceding tile and the special exact-vertex path.
	return offset >= 1.0f && offset < 127.0f;
}

inline bool Locate(XY origin, XY pos, Sample& out) {
	out.cell = {pos.x - origin.x, pos.y - origin.y};
	if (!(out.cell.x >= 0 && out.cell.x < 4096 && out.cell.y >= 0 && out.cell.y < 4096)) return false;
	const Index x = static_cast<Index>(out.cell.x) >> 7;
	const Index y = static_cast<Index>(out.cell.y) >> 7;
	out.local = {pos.x - (origin.x + float(x * 128)), pos.y - (origin.y + float(y * 128))};
	if (!Interior(out.local.x) || !Interior(out.local.y)) return false;
	out.quadrant = {x >> 4, y >> 4};
	out.block = {pos.x - (origin.x + float(out.quadrant.x * 2048)),
	             pos.y - (origin.y + float(out.quadrant.y * 2048))};
	out.shape = out.blockIndex = out.quadrant.x + 2 * out.quadrant.y;
	out.tile = {x & 15, y & 15};
	out.right = (x ^ y) & 1;
	const float side = out.right ? (out.local.x + out.local.y - 128.0f) : (out.local.y - out.local.x);
	if (std::abs(side) < 0.001f) return false;
	out.upper = side > 0;
	const Tile& t = kTiles[out.tile.y * 16 + out.tile.x];
	out.corners[0] = t.tips[out.upper];
	out.corners[1] = t.diagonal[0];
	out.corners[2] = t.diagonal[1];
	return true;
}

// The engine compares rounded square roots. Use squared distances only for well
// separated results. Read live positions, even for apparently regular grids.
template<class ReadVertex>
inline bool Resolve(Pair cell, XY pos, Sample& out, ReadVertex read) {
	const XY origin{float(cell.x) * 4096, float(cell.y) * 4096};
	if (!Locate(origin, pos, out)) return false;
	float best = 65537, second = 65537;
	for (Index corner : out.corners) {
		const Point v = read(out.blockIndex, corner);
		const Point world{(origin.x + 2048) + v.x, (origin.y + 2048) + v.y, v.z + 0.0f};
		const float dx = world.x - pos.x, dy = world.y - pos.y;
		const float d = dx * dx + dy * dy;
		if (!(d <= 65536) || !std::isfinite(v.z)) return false;
		if (d < best) {
			second = best;
			best = d;
			out.vertex = world;
			out.nearest = corner;
		} else if (d < second) {
			second = d;
		}
	}
	return second - best > 0.125f;
}

constexpr bool SameLand(std::uint32_t requested, std::uint32_t cached, Pair land, Pair grid,
                        std::uint32_t flags, std::uint8_t cellFlags, std::uint8_t state) {
	return requested && requested == cached && land.x == grid.x && land.y == grid.y &&
	       !(flags & 0x400) && !(cellFlags & 1) && state >= 2 && state <= 6;
}

}  // namespace obng::engine::render::grass_terrain
