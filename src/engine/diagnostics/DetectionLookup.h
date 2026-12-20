#pragma once

#include <cstdint>

namespace obng::engine::detection {

// Opaque integer identities. Only the adapter may read a live list node.
template <class Id>
struct Node {
	Id state, actor, next;
};

template <class Id>
struct Result {
	Id state;
	unsigned visited;
	Id first = 0;
};

template <class Id, class Reader>
Result<Id> Walk(Id head, Id target, Reader read) {
	unsigned count = 0;
	Id first = 0;
	while (head) {
		const Node<Id> item = read(head);
		if (!item.state) {
			break;
		}
		if (!count++) {
			first = item.state;
		}
		if (item.actor == target) {
			return {item.state, count, first};
		}
		head = item.next;
	}
	return {0, count, first};
}

struct Counts {
	unsigned calls = 0, misses = 0, deepest = 0;
	unsigned same = 0, sameMiss = 0, older = 0, changed = 0, changedSame = 0, wrong = 0;
	unsigned long long nodes = 0, sameNodes = 0, olderNodes = 0;
	unsigned recent = 0, recentWrong = 0;
	unsigned long long recentNodes = 0;
};

// Model reuse of the three most recently requested distinct targets for one observer.
// A head change discards the window. An unchanged head cannot prove interior lifetime.
template <class Id>
class Recent {
	struct Item {
		Id target, result;
	};
	Item items[3]{};
	Id owner = 0, first = 0;
	unsigned size = 0;

public:
	void Reset() { size = 0; }

	void Observe(Counts& c, Id process, Id target, Result<Id> walk, Id actual) {
		if (process != owner || walk.first != first) {
			Reset();
			owner = process;
			first = walk.first;
		}
		unsigned at = 0;
		while (at < size && items[at].target != target) {
			++at;
		}
		if (at < size) {
			if (items[at].result == actual) {
				++c.recent;
				c.recentNodes += walk.visited;
			} else {
				++c.recentWrong;
			}
		} else if (size < 3) {
			++size;
		} else {
			at = 2;
		}
		for (; at > 0; --at) {
			items[at] = items[at - 1];
		}
		items[0] = {target, actual};
	}
};

// A direct-mapped prediction, never used to return a state or dereference a saved identity.
// Collisions evict a prediction. Reuse counts include identical misses. No lifetime claim.
template <class Id, unsigned Slots = 16384, unsigned Sites = 64>
class Census {
	static_assert(Slots && !(Slots & (Slots - 1)));
	struct Prediction {
		Id owner, target, state;
		std::uint64_t step;
	};
	struct Site {
		Id pc;
		Counts counts;
	};
	Prediction history[Slots]{};
	Site sites[Sites]{};
	Counts other{};
	Recent<Id> recent;
	std::uint64_t step = 1;

	Counts& ForCaller(Id pc) {
		unsigned at = static_cast<unsigned>(pc) % Sites;
		for (unsigned i = 0; i < Sites; ++i) {
			auto& site = sites[at];
			if (!site.counts.calls || site.pc == pc) {
				site.pc = pc;
				return site.counts;
			}
			at = (at + 1) % Sites;
		}
		return other;
	}

public:
	void Step() {
		++step;
		recent.Reset();
	}

	void Record(Id pc, Id owner, Id target, Result<Id> walk, Id actual) {
		auto& c = ForCaller(pc);
		recent.Observe(c, owner, target, walk, actual);
		++c.calls;
		c.nodes += walk.visited;
		c.misses += actual == 0;
		c.wrong += actual != walk.state;
		if (walk.visited > c.deepest) {
			c.deepest = walk.visited;
		}
		const unsigned hash = static_cast<unsigned>((owner >> 3) * 2654435761u ^ (target >> 3) * 2246822519u);
		auto& p = history[(hash ^ (hash >> 16)) & (Slots - 1)];
		if (p.step && p.owner == owner && p.target == target) {
			if (p.state != actual) {
				++c.changed;
				c.changedSame += p.step == step;
			} else if (p.step == step) {
				++c.same;
				c.sameMiss += actual == 0;
				c.sameNodes += walk.visited;
			} else {
				++c.older;
				c.olderNodes += walk.visited;
			}
		}
		p = {owner, target, actual, step};
	}

	template <class Emit>
	void Flush(Emit emit) {
		for (auto& site : sites) {
			if (site.counts.calls) {
				emit(site.pc, site.counts);
				site = {};
			}
		}
		if (other.calls) {
			emit(0, other);
			other = {};
		}
	}
};

template <class Id>
class Intervals : public Census<Id> {
	unsigned long long start = 0;
	unsigned steps = 0;

public:
	template <class Emit>
	void Begin(unsigned long long nowMs, Emit emit) {
		if (steps && nowMs >= start + 1000) {
			this->Flush([&](Id pc, const Counts& c) { emit(start, nowMs, steps, pc, c); });
			steps = 0;
		}
		if (!steps++) {
			start = nowMs;
		}
		this->Step();
	}
};

template <class Log>
void Report(Log log, unsigned long long from, unsigned long long to, unsigned steps, unsigned long long caller,
            const Counts& c, unsigned skipped) {
	log("DetectionLookup %llu %llu %u %llu %u %u %llu %u %u %u %llu %u %llu %u %u %u %u %u %llu %u",
	    from, to, steps, caller, c.calls, c.misses, c.nodes, c.deepest, c.same, c.sameMiss, c.sameNodes,
	    c.older, c.olderNodes, c.changed, c.changedSame, c.wrong, skipped, c.recent, c.recentNodes, c.recentWrong);
}

}  // namespace obng::engine::detection
