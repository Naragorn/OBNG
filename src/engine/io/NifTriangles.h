#pragma once
#include "NifAssets.h"

#include <cmath>

// The triangle side of what PyFFI's "optimize" does to a model: equal vertices once,
// strips as plain triangles, triangles in an order that reuses transformed vertices.
namespace obng::engine::nif::triangles {
using Index = std::uint16_t;
using List = std::vector<Index>;

// Without the empty triangles that join strips, wound as the strip winds them.
inline List Unroll(const Geometry& g) {
	List out;
	auto add = [&](Index a, Index b, Index c) {
		if (a != b && b != c && a != c) out.insert(out.end(), {a, b, c});
	};
	if (g.strips.empty()) {
		for (std::size_t i = 0; i + 2 < g.indices.size(); i += 3) add(g.indices[i], g.indices[i + 1], g.indices[i + 2]);
		return out;
	}
	std::size_t at = 0;
	for (auto length : g.strips) {
		for (unsigned i = 0; i + 2 < length; ++i) {
			const auto* p = g.indices.data() + at + i;
			if (i % 2) add(p[1], p[0], p[2]);
			else add(p[0], p[1], p[2]);
		}
		at += length;
	}
	return out;
}

// Steps two values may share: a thousandth, for texture coordinates a hundred-thousandth.
inline double Steps(unsigned width) { return width == 8 ? 1e5 : 1e3; }

// Every vertex as whole steps, one row each. Empty when a value does not fit.
inline std::vector<std::int32_t> Rounded(const Geometry& g, unsigned& row) {
	row = 0;
	for (auto w : g.widths) row += w / 4;
	std::vector<std::int32_t> out(static_cast<std::size_t>(row) * g.count);
	unsigned column = 0;
	for (std::size_t s = 0; s < g.streams.size(); ++s) {
		const auto n = g.widths[s] / 4;
		const auto steps = Steps(g.widths[s]);
		for (unsigned v = 0; v < g.count; ++v)
			for (unsigned k = 0; k < n; ++k) {
				float f;
				std::memcpy(&f, g.streams[s].data() + 4 * (static_cast<std::size_t>(v) * n + k), 4);
				const auto scaled = f * steps;
				if (!(std::abs(scaled) < 2e9)) return {};
				out[static_cast<std::size_t>(v) * row + column + k] = static_cast<std::int32_t>(std::floor(scaled + 0.5));
			}
		column += n;
	}
	return out;
}

// For each vertex the first one equal to it. Empty when a value cannot be compared.
inline List Same(const Geometry& g) {
	unsigned row;
	const auto rows = Rounded(g, row);
	if (rows.empty()) return {};
	std::size_t size = 16;
	while (size < 2 * static_cast<std::size_t>(g.count)) size *= 2;
	std::vector<std::uint32_t> table(size, None);
	List first(g.count);
	for (unsigned v = 0; v < g.count; ++v) {
		const auto* mine = rows.data() + static_cast<std::size_t>(v) * row;
		std::uint32_t hash = 2166136261u;
		for (unsigned k = 0; k < row; ++k) hash = (hash ^ static_cast<std::uint32_t>(mine[k])) * 16777619u, hash ^= hash >> 15;
		auto at = hash & (size - 1);
		while (table[at] != None && std::memcmp(rows.data() + static_cast<std::size_t>(table[at]) * row, mine, row * 4)) at = (at + 1) & (size - 1);
		if (table[at] == None) table[at] = v;
		first[v] = static_cast<Index>(table[at]);
	}
	return first;
}

constexpr unsigned Cache = 16;

// Vertices transformed with a first-in-first-out cache of `Cache`.
inline unsigned Transforms(const List& tris, unsigned vertices) {
	std::vector<unsigned> stamp(vertices, 0);
	unsigned time = Cache + 1, misses = 0;
	for (auto i : tris)
		if (time - stamp[i] > Cache) { stamp[i] = time++; ++misses; }
	return misses;
}

// Sander, Nehab, Barczak 2007 ("Tipsify"): fans around one vertex after the other,
// the next one being the oldest still in the cache with triangles left. Linear.
inline List Reorder(const List& tris, unsigned vertices) {
	std::vector<unsigned> live(vertices + 1, 0), start(vertices + 1, 0), stamp(vertices, 0);
	for (auto i : tris) ++live[i];
	for (unsigned v = 0; v < vertices; ++v) start[v + 1] = start[v] + live[v];
	std::vector<unsigned> around(tris.size()), fill(start.begin(), start.end() - 1);
	for (unsigned i = 0; i < tris.size(); ++i) around[fill[tris[i]]++] = i / 3;
	std::vector<bool> done(tris.size() / 3);
	std::vector<unsigned> dead, ring;
	List out;
	out.reserve(tris.size());
	unsigned time = Cache + 1, cursor = 0, fan = tris.empty() ? None : tris.front();
	while (fan != None) {
		ring.clear();
		for (auto a = start[fan]; a < start[fan + 1]; ++a) {
			const auto t = around[a];
			if (done[t]) continue;
			done[t] = true;
			for (unsigned k = 0; k < 3; ++k) {
				const auto v = tris[3 * t + k];
				out.push_back(v);
				dead.push_back(v);
				ring.push_back(v);
				--live[v];
				if (time - stamp[v] > Cache) stamp[v] = time++;
			}
		}
		fan = None;
		unsigned best = 0;
		for (auto v : ring) {
			if (!live[v]) continue;
			const auto age = time - stamp[v];
			const auto rank = age + 2 * live[v] <= Cache ? age + 1 : 1;
			if (rank > best) { best = rank; fan = v; }
		}
		while (fan == None && !dead.empty()) {
			if (live[dead.back()]) fan = dead.back();
			dead.pop_back();
		}
		while (fan == None && cursor < vertices) {
			if (live[cursor]) fan = cursor;
			++cursor;
		}
	}
	return out;
}

struct Plan {
	List tris, keep;  // keep: the old vertex behind each new one
	bool worth = false;
};

// `ordered`: blended shapes are drawn in the order of their triangles, so it stays.
inline Plan Tidy(const Geometry& g, bool ordered) {
	Plan out;
	const auto first = Same(g);
	if (first.empty()) return out;
	auto tris = Unroll(g);
	const auto before = Transforms(tris, g.count);
	std::size_t kept = 0;
	for (std::size_t i = 0; i + 2 < tris.size(); i += 3) {
		const Index a = first[tris[i]], b = first[tris[i + 1]], c = first[tris[i + 2]];
		if (a == b || b == c || a == c) continue;
		tris[kept++] = a; tris[kept++] = b; tris[kept++] = c;
	}
	tris.resize(kept);
	if (tris.empty()) return out;
	if (!ordered) {
		auto better = Reorder(tris, g.count);
		if (Transforms(better, g.count) < Transforms(tris, g.count)) tris = std::move(better);
	}
	const auto after = Transforms(tris, g.count);
	std::vector<unsigned> fresh(g.count, None);
	for (auto& i : tris) {
		if (fresh[i] == None) {
			fresh[i] = static_cast<unsigned>(out.keep.size());
			out.keep.push_back(i);
		}
		i = static_cast<Index>(fresh[i]);
	}
	// A list that hardly gains stays as the author wrote it. Several strips are several draws.
	out.worth = g.strips.size() > 1 || out.keep.size() < g.count || after * 100ull < before * 97ull;
	out.tris = std::move(tris);
	return out;
}

// The triangles in a better order with every vertex where it was. Empty when that gains little.
inline List Relist(const Geometry& g, bool ordered) {
	auto tris = Unroll(g);
	if (tris.empty() || tris.size() / 3 > 65535) return {};
	const auto before = Transforms(tris, g.count);
	if (!ordered) {
		auto better = Reorder(tris, g.count);
		if (Transforms(better, g.count) < before) tris = std::move(better);
	}
	if (g.strips.size() < 2 && Transforms(tris, g.count) * 100ull >= before * 97ull) return {};
	return tris;
}
}  // namespace obng::engine::nif::triangles
