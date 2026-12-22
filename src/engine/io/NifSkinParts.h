#pragma once
#include "NifDocument.h"
#include "NifTriangles.h"

// The drawn parts of skinned shapes. The engine makes one draw call for every strip of every
// part in every pass (0x00767520), and some mods' armour has thousands of strips. They become
// one list of triangles a part. Vertices keep their numbers: weights, .egm and .tri stay good.
namespace obng::engine::nif::skin {

struct Part {
	std::size_t start, stripsAt, lengthsAt, facesAt, end;
	Geometry geo;  // counts, strips and indices only
};

inline Part Read(Reader& r) {
	Part p{};
	p.start = r.pos;
	p.geo.count = r.Short();
	p.geo.triangles = r.Short();
	const auto bones = r.Short();
	p.stripsAt = r.pos;
	const auto strips = r.Short(), each = r.Short();
	Require(each <= 8, "skin-part");
	r.Take(2 * bones);
	if (r.Flag()) r.Take(2 * p.geo.count);
	if (r.Flag()) r.Take(4 * p.geo.count * each);
	p.lengthsAt = r.pos;
	unsigned points = strips ? 0 : 3 * p.geo.triangles;
	for (unsigned i = 0; i < strips; ++i) {
		p.geo.strips.push_back(r.Short());
		points += p.geo.strips.back();
	}
	const bool faces = r.Flag();
	p.facesAt = r.pos;
	if (faces) {
		const auto data = r.Take(2 * points);
		p.geo.indices.resize(points);
		if (points) std::memcpy(p.geo.indices.data(), data.data(), data.size());
		for (auto i : p.geo.indices) Require(i < p.geo.count, "index");
	}
	p.end = r.pos;
	if (r.Flag()) r.Take(p.geo.count * each);
	return p;
}

struct Counts { unsigned parts = 0, draws = 0; };

inline void Tidy(Document::Item& item, bool ordered, Counts& out) {
	Reader r{item.bytes};
	std::vector<Part> parts(r.Word());
	for (auto& p : parts) p = Read(r);
	Bytes fresh;
	std::size_t copied = 0;
	const View old(item.bytes);
	auto copy = [&](std::size_t to) {
		Document::Append(fresh, old.subspan(copied, to - copied));
		copied = to;
	};
	for (const auto& p : parts) {
		if (p.geo.indices.empty()) continue;
		const auto tris = triangles::Relist(p.geo, ordered);
		if (tris.empty()) continue;
		copy(p.start + 2);
		Document::Number(fresh, static_cast<unsigned>(tris.size() / 3), 2);
		copied = p.start + 4;
		copy(p.stripsAt);
		Document::Number(fresh, 0, 2);
		copied = p.stripsAt + 2;
		copy(p.lengthsAt);
		fresh.push_back(1);
		Document::Append(fresh, View(reinterpret_cast<const std::uint8_t*>(tris.data()), 2 * tris.size()));
		copied = p.end;
		++out.parts;
		if (p.geo.strips.size() > 1) out.draws += static_cast<unsigned>(p.geo.strips.size() - 1);
	}
	if (!copied) return;
	copy(old.size());
	item.bytes = std::move(fresh);
}
}  // namespace obng::engine::nif::skin
