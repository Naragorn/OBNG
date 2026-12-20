#pragma once
#include "NifBatch.h"

namespace obng::engine::nif::merge {
// All offsets refer to the immutable source. Copy unchanged spans once,
// omitting retired blocks and repairing all surviving references.
class Rewrite {
public:
	Rewrite(const SceneData& s, const Clusters& groups) : s_(s), ids_(s.blocks.size()) {
		for (const auto& cluster : groups) {
			const auto& group = cluster.shapes;
			for (std::size_t i = 1; i < group.size(); ++i) {
				const auto& b = s.blocks[group[i]];
				Drop(group[i]);
				Drop(b.data);
				for (auto id : b.extras) Drop(id);
			}
		}
		unsigned count = 0;
		Bytes types;
		for (unsigned i = 0; i < ids_.size(); ++i) {
			if (ids_[i] == None) continue;
			ids_[i] = count++;
			Append(types, s.input.subspan(s.typeTableAt + 2 * i, 2));
		}
		Require(ids_[s.root] != None, "lost-root");
		Number(s.blockCountAt, count);
		Replace(s.typeTableAt, s.blocks.size() * 2, std::move(types));
	}

	unsigned Id(unsigned before) const { return before == None ? None : ids_[before]; }

	void Children() {
		for (auto& b : s_.blocks) {
			if (!b.childrenAt || b.children.empty()) continue;
			Bytes kept;
			for (auto id : b.children) {
				if (id == None || Id(id) != None) AppendNumber(kept, Id(id));
			}
			Number(b.childrenAt, static_cast<unsigned>(kept.size() / 4));
			Replace(b.childrenAt + 4, b.children.size() * 4, std::move(kept));
		}
	}

	void References(const std::vector<std::size_t>& links) {
		std::size_t i = 0;
		for (auto at : links) {
			while (i < ids_.size() && at >= s_.blocks[i].end) ++i;
			if (i < ids_.size()) {
				const auto& b = s_.blocks[i];
				if (ids_[i] == None || (b.childrenAt && at >= b.childrenAt)) continue;
			}
			std::uint32_t ref;
			std::memcpy(&ref, s_.input.data() + at, 4);
			if (ref == None) continue;
			Require(Id(ref) != None, "retired-reference");
			if (ref != Id(ref)) Number(at, Id(ref));
		}
	}

	void GeometryData(const Cluster& cluster) {
		const auto& group = cluster.shapes;
		const auto& b = s_.blocks[group.front()];
		const auto& g = s_.blocks[b.data].geo;
		unsigned total = 0;
		for (auto id : group) total += Geo(id).count;
		Number(g.countAt, total, 2);
		for (unsigned j = 0; j < g.streams.size(); ++j) {
			Bytes stream;
			stream.reserve(g.widths[j] * total);
			for (auto id : group) Append(stream, Geo(id).streams[j]);
			Replace(Pos(g.streams[j]), g.streams[j].size(), std::move(stream));
		}
		const auto& sphere = cluster.coverage.bound;
		Bytes bounds(16);
		std::memcpy(bounds.data(), sphere.data(), bounds.size());
		Replace(Pos(g.bounds), 16, std::move(bounds));
		if (!b.extras.empty()) Tangents(group, total);
		const auto indices = Joined(s_, group);
		const auto n = static_cast<unsigned>(indices.size());
		Bytes payload;
		if (g.strips.empty()) {
			AppendNumber(payload, n / 3, 2);
			AppendNumber(payload, n);
		} else {
			AppendNumber(payload, n - 2, 2);
			AppendNumber(payload, 1, 2);
			AppendNumber(payload, n, 2);
		}
		payload.push_back(1);
		Append(payload, View(reinterpret_cast<const std::uint8_t*>(indices.data()), n * 2));
		Replace(g.trianglesAt, g.indexAt + g.indices.size() * 2 - g.trianglesAt, std::move(payload));
	}

	Bytes Apply() {
		std::sort(changes_.begin(), changes_.end(), [](const Change& a, const Change& b) { return a.at < b.at; });
		Bytes out;
		out.reserve(s_.input.size());
		std::size_t at = 0;
		for (auto& c : changes_) {
			Require(at <= c.at && c.at <= s_.input.size() && c.length <= s_.input.size() - c.at, "edit-range");
			Append(out, s_.input.subspan(at, c.at - at));
			Append(out, c.payload);
			at = c.at + c.length;
		}
		Append(out, s_.input.subspan(at));
		return out;
	}

private:
	static void Append(Bytes& bytes, View data) {
		Require(data.size() <= MaxFile - bytes.size(), "output-size");
		if (!data.empty()) bytes.insert(bytes.end(), data.begin(), data.end());
	}
	static void AppendNumber(Bytes& bytes, std::uint32_t n, unsigned width = 4) {
		Require(width == 4 || (width == 2 && n <= 65535), "short-overflow");
		Append(bytes, View(reinterpret_cast<const std::uint8_t*>(&n), width));
	}

	const Geometry& Geo(unsigned id) const { return s_.blocks[s_.blocks[id].data].geo; }
	std::size_t Pos(View bytes) const { return static_cast<std::size_t>(bytes.data() - s_.input.data()); }

	void Tangents(const Group& group, unsigned count) {
		const auto& first = s_.blocks[s_.blocks[group.front()].extras.front()];
		Bytes bytes;
		bytes.reserve(24 * count);
		for (unsigned part : {0u, 1u}) {
			for (auto id : group) {
				const auto& x = s_.blocks[s_.blocks[id].extras.front()];
				const auto size = 12 * Geo(id).count;
				Append(bytes, x.extra.subspan(part * size, size));
			}
		}
		Number(Pos(first.extra) - 4, count * 24);
		Replace(Pos(first.extra), first.extra.size(), std::move(bytes));
	}

	void Drop(unsigned id) {
		Require(id < ids_.size() && ids_[id] != None, "shared-block");
		ids_[id] = None;
		const auto& b = s_.blocks[id];
		Replace(b.start, b.end - b.start, {});
	}

	void Replace(std::size_t pos, std::size_t length, Bytes bytes) {
		changes_.push_back({pos, length, std::move(bytes)});
	}

	void Number(std::size_t pos, std::uint32_t n, unsigned width = 4) {
		Bytes bytes;
		AppendNumber(bytes, n, width);
		Replace(pos, width, std::move(bytes));
	}
	struct Change { std::size_t at, length; Bytes payload; };
	const SceneData& s_;
	std::vector<Change> changes_;
	std::vector<unsigned> ids_;
};
}  // namespace obng::engine::nif::merge
