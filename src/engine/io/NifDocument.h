#pragma once
#include "NifAssets.h"

#include <deque>

namespace obng::engine::nif {
// An editable copy of a parsed model: one byte buffer a block, with the places of
// its references. Numbers of blocks stay as they were read until Write; new blocks
// get the next ones. Blocks nothing refers to are left out.
class Document {
public:
	struct Item {
		std::string type;
		Bytes bytes;
		std::vector<std::size_t> links;
	};
	std::deque<Item> items;  // Add leaves references to the others valid.
	unsigned root;

	Document(const SceneData& s, const std::vector<std::size_t>& links) : root(s.root), input_(s.input), countAt_(s.blockCountAt) {
		auto link = links.begin();
		for (const auto& b : s.blocks) {
			Item item{std::string(b.type), Bytes(input_.begin() + b.start, input_.begin() + b.end), {}};
			for (; link != links.end() && *link < b.end; ++link) {
				Require(*link >= b.start, "link-order");
				item.links.push_back(*link - b.start);
			}
			items.push_back(std::move(item));
			order_.push_back(static_cast<unsigned>(order_.size()));
		}
	}

	static std::uint32_t Word(const Item& item, std::size_t at) {
		Require(at + 4 <= item.bytes.size(), "edit-range");
		std::uint32_t n;
		std::memcpy(&n, item.bytes.data() + at, 4);
		return n;
	}
	static void SetWord(Item& item, std::size_t at, std::uint32_t n) {
		Require(at + 4 <= item.bytes.size(), "edit-range");
		std::memcpy(item.bytes.data() + at, &n, 4);
	}

	// Replaces a span. References inside it are gone, those behind it move along.
	static void Splice(Item& item, std::size_t at, std::size_t length, View with) {
		Require(at <= item.bytes.size() && length <= item.bytes.size() - at, "edit-range");
		std::erase_if(item.links, [&](auto link) { return link >= at && link < at + length; });
		for (auto& link : item.links)
			if (link >= at + length) link = link - length + with.size();
		const auto from = item.bytes.begin() + static_cast<std::ptrdiff_t>(at);
		const auto next = item.bytes.erase(from, from + static_cast<std::ptrdiff_t>(length));
		item.bytes.insert(next, with.begin(), with.end());
	}

	// Drops the entries of a counted reference list that `drop` names. Returns how many.
	template <typename Drop> unsigned Filter(Item& item, std::size_t listAt, Drop drop) {
		const auto count = Word(item, listAt);
		unsigned gone = 0;
		for (unsigned i = 0; i < count; ++i) {
			const auto at = listAt + 4 + 4 * static_cast<std::size_t>(i - gone);
			if (!drop(Word(item, at))) continue;
			Splice(item, at, 4, {});
			++gone;
		}
		if (gone) SetWord(item, listAt, count - gone);
		return gone;
	}

	// Points every reference to block i at now[i].
	void Redirect(const std::vector<unsigned>& now) {
		for (auto& item : items)
			for (auto at : item.links) {
				const auto ref = Word(item, at);
				if (ref != None && ref < now.size() && now[ref] != ref) SetWord(item, at, now[ref]);
			}
	}

	// A new block, written just before `before`: Havok's blocks need their parts first.
	unsigned Add(Item item, unsigned before) {
		const auto id = static_cast<unsigned>(items.size());
		items.push_back(std::move(item));
		order_.insert(std::find(order_.begin(), order_.end(), before), id);
		return id;
	}

	Bytes Write() const {
		const auto used = Used();
		std::vector<unsigned> ids(items.size(), None);
		std::vector<Text> types;
		Bytes indices, body;
		unsigned count = 0;
		for (auto i : order_) {
			if (!used[i]) continue;
			ids[i] = count++;
			const Text type = items[i].type;
			auto known = std::find(types.begin(), types.end(), type);
			if (known == types.end()) known = types.insert(known, type);
			Number(indices, static_cast<unsigned>(known - types.begin()), 2);
		}
		Require(count <= 16384 && types.size() <= 512, "block-limit");
		Bytes out(input_.begin(), input_.begin() + static_cast<std::ptrdiff_t>(countAt_));
		Number(out, count, 4);
		// The user version and three short texts about the export stay.
		auto at = countAt_ + 8;
		for (int i = 0; i < 3; ++i) at += 1 + input_[at];
		Append(out, input_.subspan(countAt_ + 4, at - countAt_ - 4));
		Number(out, static_cast<unsigned>(types.size()), 2);
		for (auto type : types) {
			Number(out, static_cast<unsigned>(type.size()), 4);
			Append(out, View(reinterpret_cast<const std::uint8_t*>(type.data()), type.size()));
		}
		Append(out, indices);
		Number(out, 0, 4);
		for (auto i : order_) {
			if (!used[i]) continue;
			const auto start = out.size();
			Append(out, items[i].bytes);
			for (auto link : items[i].links) {
				const auto ref = Word(items[i], link);
				if (ref != None) std::memcpy(out.data() + start + link, &ids[ref], 4);
			}
		}
		Number(out, 1, 4);
		Number(out, ids[root], 4);
		return out;
	}

	static void Append(Bytes& out, View bytes) {
		Require(bytes.size() <= MaxFile - out.size(), "output-size");
		out.insert(out.end(), bytes.begin(), bytes.end());
	}
	static void Number(Bytes& out, std::uint32_t n, unsigned width) {
		Require(width == 4 || n < (1u << (8 * width)), "short-overflow");
		Append(out, View(reinterpret_cast<const std::uint8_t*>(&n), width));
	}
	static void Real(Bytes& out, float f) { Append(out, View(reinterpret_cast<const std::uint8_t*>(&f), 4)); }

private:
	std::vector<bool> Used() const {
		std::vector<bool> used(items.size());
		std::vector<unsigned> open{root};
		used[root] = true;
		while (!open.empty()) {
			const auto& item = items[open.back()];
			open.pop_back();
			for (auto at : item.links) {
				const auto ref = Word(item, at);
				if (ref == None) continue;
				Require(ref < items.size(), "reference");
				if (!used[ref]) { used[ref] = true; open.push_back(ref); }
			}
		}
		return used;
	}

	View input_;
	std::size_t countAt_;
	std::vector<unsigned> order_;
};
}  // namespace obng::engine::nif
