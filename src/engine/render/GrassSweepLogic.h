#pragma once

#include <array>
#include <cstdint>

namespace obng::engine::render::grass_sweep {

using Word = std::uint32_t;
enum class Answer { Original, Yes, No };

// The list and endpoint handles are equality tokens only. Each walk starts
// at the live head from the game's own lookup. Nothing follows an old link.
struct List {
	Word id, first, last, count;
	bool operator==(const List&) const = default;
};
struct Item { Word next, seed; };

// One synchronous camera update. AddTail invalidates the affected list
// before insertion. Without an insertion, every removal strictly shrinks
// its length. A new list at a recycled address also needs an insertion
// before it can have any members.
class Index {
public:
	void Begin() {
		lists_.fill({});
		heads_.fill(0);
		used_ = 0;
	}

	void Invalidate(Word id) {
		if (auto* saved = Slot(id); saved && saved->id) saved->count = 0;
	}

	template<class Read>
	Answer Find(List live, Word seed, Read&& read) {
		if (!live.id || !live.first || !live.last || live.count < 12 || live.count > kCapacity)
			return Answer::Original;
		List* list = Slot(live.id);
		if (!list) return Answer::Original;
		const auto tag = static_cast<Link>(list - lists_.data());
		if (!list->id) {
			*list = live;
			if (!Build(live, tag, read)) list->count = 0;
		}
		if (*list != live) {
			list->count = 0;
			return Answer::Original;
		}
		Link link = heads_[Bucket(seed, tag)];
		for (unsigned i = 0; link && i < 16; ++i) {
			const auto& entry = seeds_[link - 1];
			if (entry.tag == tag && entry.seed == seed) return Answer::Yes;
			link = entry.next;
		}
		return link ? Answer::Original : Answer::No;
	}

	Word Walked() const { return used_; }

private:
	using Link = std::uint16_t;
	struct Entry { Word seed; Link tag, next; };
	static constexpr Word kCapacity = 8192;
	static_assert(sizeof(Entry) == 8);
	std::array<Entry, kCapacity> seeds_;
	std::array<Link, 4096> heads_;
	std::array<List, 128> lists_;
	Word used_;

	List* Slot(Word id) {
		const Word start = (id * 0x9e3779b9u) >> 25;
		for (Word i = 0; i < 8; ++i) {
			List& slot = lists_[(start + i) & 127];
			if (!slot.id || slot.id == id) return &slot;
		}
		return nullptr;
	}

	static Word Bucket(Word seed, Word tag) {
		return ((seed ^ (tag * 0x85ebca6bu)) * 0x9e3779b9u) >> 20;
	}

	template<class Read>
	bool Build(List list, Link tag, Read& read) {
		if (list.count > kCapacity - used_) return false;
		Word node = list.first;
		for (Word i = 0; i < list.count; ++i) {
			if (!node || (i + 1 == list.count && node != list.last)) return false;
			const Item item = read(node);
			Link& head = heads_[Bucket(item.seed, tag)];
			seeds_[used_] = {item.seed, tag, head};
			head = static_cast<Link>(++used_);
			node = item.next;
		}
		return !node;
	}
};

}  // namespace obng::engine::render::grass_sweep
