// The broad phase's cache for one box (src/engine/havok/SweepCacheLogic.h):
// random worlds of bodies, with many equal values and with markers, against a
// plain reading of the original (every body tested by value, the end points
// sorted by value); the conversion to 16-bit values, the refusals, the
// comparison itself, and what a cache costs.

#include "Check.h"
#include "engine/havok/SweepCacheLogic.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

namespace sc = obng::engine::havok::sweep_cache;
using sc::EndPoint;
using sc::Node;

namespace {

struct World {
	std::vector<Node> nodes;
	std::vector<EndPoint> points[3];
	std::vector<std::uint16_t> low[3], high[3];  // by node: the values

	sc::Sweep View() const {
		sc::Sweep s;
		s.nodes = nodes.data();
		s.nodeCount = static_cast<std::uint32_t>(nodes.size());
		for (int a = 0; a < 3; ++a) {
			s.axes[a] = {points[a].data(), static_cast<std::uint32_t>(points[a].size())};
		}
		return s;
	}
};

std::uint16_t& Min(Node& n, int a) { return a == 0 ? n.minX : a == 1 ? n.minY : n.minZ; }
std::uint16_t& Max(Node& n, int a) { return a == 0 ? n.maxX : a == 1 ? n.maxY : n.maxZ; }

// `grid`: values are multiples of it, so a big one makes many equal values.
World MakeWorld(std::mt19937& rng, std::uint32_t bodies, std::uint32_t grid, std::uint32_t largest) {
	World w;
	w.nodes.resize(bodies + 1);
	for (int a = 0; a < 3; ++a) {
		w.low[a].resize(bodies + 1);
		w.high[a].resize(bodies + 1);
		w.points[a].push_back({0, 0});
		for (std::uint32_t n = 1; n <= bodies; ++n) {
			const std::uint32_t low = (rng() % 0xF000u) / grid * grid & 0xFFFEu;
			const std::uint32_t high = std::min<std::uint32_t>(low + rng() % largest / grid * grid, 0xFFF0u) | 1u;
			w.low[a][n] = static_cast<std::uint16_t>(low);
			w.high[a][n] = static_cast<std::uint16_t>(high);
			w.points[a].push_back({w.low[a][n], static_cast<std::uint16_t>(n)});
			w.points[a].push_back({w.high[a][n], static_cast<std::uint16_t>(n)});
		}
		std::shuffle(w.points[a].begin() + 1, w.points[a].end(), rng);
		std::sort(w.points[a].begin() + 1, w.points[a].end(), [](const EndPoint& x, const EndPoint& y) { return x.value < y.value; });
		w.points[a].push_back({0xFFFC, 0});
		for (std::uint32_t i = 1; i + 1 < w.points[a].size(); ++i) {
			const EndPoint p = w.points[a][i];
			((p.value & 1) != 0 ? Max(w.nodes[p.node], a) : Min(w.nodes[p.node], a)) = static_cast<std::uint16_t>(i);
		}
		Max(w.nodes[0], a) = static_cast<std::uint16_t>(w.points[a].size() - 1);
	}
	for (std::uint32_t n = 1; n <= bodies; ++n) {
		w.nodes[n].handle = 0x10000000u + n * 16 + (rng() % 50 == 0 ? 1u : 0u);
	}
	return w;
}

// The original by values: bodies in the order of their nodes, then a sort by value alone.
std::vector<EndPoint> Plain(const World& w, const sc::Box& box, std::uint32_t* bodies) {
	std::vector<std::uint32_t> in;
	for (std::uint32_t n = 1; n < w.nodes.size(); ++n) {
		bool overlaps = (w.nodes[n].handle & 1) == 0;
		for (int a = 0; a < 3; ++a) {
			overlaps = overlaps && w.low[a][n] < box.high[a] && w.high[a][n] >= box.low[a];
		}
		if (overlaps) {
			in.push_back(n);
		}
	}
	*bodies = static_cast<std::uint32_t>(in.size());
	std::vector<EndPoint> out;
	for (int a = 0; a < 3; ++a) {
		out.push_back({0, 0});
		const auto begin = out.size();
		for (const std::uint32_t n : in) {
			out.push_back({w.low[a][n], static_cast<std::uint16_t>(n)});
			out.push_back({w.high[a][n], static_cast<std::uint16_t>(n)});
		}
		std::sort(out.begin() + static_cast<std::ptrdiff_t>(begin), out.end(), [](const EndPoint& x, const EndPoint& y) { return x.value < y.value; });
		out.push_back({0xFFFC, 0});
	}
	return out;
}

sc::Box RandomBox(std::mt19937& rng, std::uint32_t largest) {
	sc::Box box;
	for (int a = 0; a < 3; ++a) {
		box.low[a] = rng() % 0xF000u & 0xFFFEu;
		box.high[a] = std::min<std::uint32_t>(box.low[a] + rng() % largest, 0xFFF0u) | 1u;
	}
	return box;
}

void RandomWorlds() {
	std::mt19937 rng(20261228);
	unsigned different = 0, ties = 0, caches = 0;
	std::uint64_t found = 0;
	for (int round = 0; round < 400; ++round) {
		const std::uint32_t bodies = round < 20 ? static_cast<std::uint32_t>(round) : 1 + rng() % 700;
		const World w = MakeWorld(rng, bodies, round % 3 == 0 ? 2048 : 2, 1 + rng() % 0x4000);
		for (int q = 0; q < 20; ++q) {
			const sc::Box box = RandomBox(rng, 1 + rng() % 0x8000);
			std::uint32_t expected = 0;
			const std::vector<EndPoint> plain = Plain(w, box, &expected);
			std::vector<EndPoint> out(plain.size() + 1, EndPoint{0xABCD, 0xABCD});
			const sc::Result r = sc::Build(w.View(), box, out.data());
			const sc::Same same = sc::Compare(plain.data(), out.data(), static_cast<std::uint32_t>(plain.size()));
			different += !r.done || r.bodies != expected || same == sc::Same::kNo || out.back().value != 0xABCD;
			ties += same == sc::Same::kUpToTies;
			found += expected;
			++caches;
		}
	}
	Check(different == 0, "8000 random caches: the plain reading's bodies, values and places, nothing written behind");
	Check(ties > 100, "the coarse worlds did have equal values in another order");
	Check(found > caches, "the boxes did hold bodies");
	std::printf("%u caches, %.1f bodies a cache, %u with ties in another order\n", caches, static_cast<double>(found) / caches, ties);
}

void Values() {
	const float offsetLow[4] = {1000.0f, 1000.0f, 1000.0f, 0.0f};
	const float offsetHigh[4] = {1000.03f, 1000.03f, 1000.03f, 0.0f};
	const float scale[4] = {32.766f, 32.766f, 32.766f, 0.0f};
	const float low[4] = {-1000.0f, 0.0f, -5000.0f, 7.0f};
	const float high[4] = {-999.0f, 10.0f, 5000.0f, 7.0f};
	const sc::Box box = sc::ToBox(low, high, offsetLow, offsetHigh, scale);
	Check(box.low[0] == 0 && box.low[1] == 32766 && box.low[2] == 0, "the lower corner: bit 0 cleared, clipped at 0");
	Check(box.high[0] == 33 && box.high[1] == 33095 && box.high[2] == 65533, "the upper corner: bit 0 set, clipped at 65532");
}

void Refusals() {
	std::mt19937 rng(5);
	const World w = MakeWorld(rng, 40, 2, 0x1000);
	std::vector<EndPoint> out(3 * sc::PointsFor(40), EndPoint{0xABCD, 0xABCD});
	sc::Box past = RandomBox(rng, 100);
	past.high[1] = 65533;  // past the last sentinel's value
	Check(!sc::Build(w.View(), past, out.data()).done && out[0].value == 0xABCD, "a box past the last sentinel is refused, nothing written");
	sc::Sweep big = w.View();
	big.axes[2].count = sc::kPointsAtMost + 1;
	Check(!sc::Build(big, RandomBox(rng, 100), out.data()).done, "an axis with more points than a signed position holds is refused");
	Check(!sc::Build(sc::Sweep{}, RandomBox(rng, 100), out.data()).done, "an empty sweep is refused");
}

void Comparison() {
	const EndPoint a[] = {{0, 0}, {4, 1}, {4, 2}, {9, 1}, {0xFFFC, 0}};
	const EndPoint tie[] = {{0, 0}, {4, 2}, {4, 1}, {9, 1}, {0xFFFC, 0}};
	const EndPoint value[] = {{0, 0}, {4, 1}, {6, 2}, {9, 1}, {0xFFFC, 0}};
	const EndPoint body[] = {{0, 0}, {4, 1}, {4, 3}, {9, 1}, {0xFFFC, 0}};
	const EndPoint twice[] = {{0, 0}, {4, 1}, {4, 1}, {9, 1}, {0xFFFC, 0}};
	Check(sc::Compare(a, a, 5) == sc::Same::kBits && sc::Compare(a, tie, 5) == sc::Same::kUpToTies, "equal, and equal up to the order of one value");
	Check(sc::Compare(a, value, 5) == sc::Same::kNo && sc::Compare(a, body, 5) == sc::Same::kNo && sc::Compare(a, twice, 5) == sc::Same::kNo, "another value, another body, a body twice: not the same");
}

void Cost() {
	std::mt19937 rng(9);
	const World w = MakeWorld(rng, 4000, 2, 0x400);
	std::vector<sc::Box> boxes;
	for (int i = 0; i < 64; ++i) {
		boxes.push_back(RandomBox(rng, 0x3000));
	}
	std::vector<EndPoint> out(3 * sc::PointsFor(4000));
	std::uint64_t bodies = 0;
	const auto t0 = std::chrono::steady_clock::now();
	for (int i = 0; i < 20000; ++i) {
		bodies += sc::Build(w.View(), boxes[static_cast<std::size_t>(i) % boxes.size()], out.data()).bodies;
	}
	const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / 20000;
	std::printf("4000 bodies, %.1f inside: %.2f us a cache\n", static_cast<double>(bodies) / 20000, us);
	Check(bodies > 0, "timed caches held bodies");
}

void Summary() {
	sc::Counts c;
	c.calls = 10;
	c.nodes = 40000;
	c.bodies = 250;
	c.compared = 9;
	c.ties = 2;
	c.sights = 7;
	c.thirdRebuilt = 4;
	c.otherOriginal = 1;
	char line[400];
	sc::FormatSummary(c, true, line, sizeof(line));
	Check(std::string(line).find("10 caches, 4000 nodes and 25.0 bodies inside a cache; 0 left to the original; compared 9, 2 with equal values in another order, 0 mismatches; 7 sight checks asked again: the second answer another in 0; the third in 0 of 4 with the rebuild's cache, in 1 of 3 with the original's") !=
	          std::string::npos,
	      "the check's summary line");
	sc::FormatSummary(sc::Counts{}, false, line, sizeof(line));
	Check(std::string(line).find("compared") == std::string::npos, "the route's line without the comparison");
}

}  // namespace

int main() {
	Values();
	RandomWorlds();
	Refusals();
	Comparison();
	Summary();
	Cost();
	return Failures();
}
