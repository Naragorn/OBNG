#pragma once

// Class A. The adapter brackets one RunDetection and invalidates on all list edits.
// Opaque identities only. A null result is a cacheable miss. Levels and sight stay live.
namespace obng::engine::detection {

enum class Mode { Off, Route, Check };
enum class Use { Seed, Reuse, Insert, Bypass };

constexpr Mode ModeOf(int value) {
	return value == 1 ? Mode::Route : value == 2 ? Mode::Check : Mode::Off;
}

template <class Id>
class PassCache {
	struct Entry {
		Id target, result;
	};
	Entry keys[3]{};
	unsigned size = 0;
	Id owner = 0, list = 0, first = 0;
	Mode mode = Mode::Off;

	void Put(unsigned index, Id target, Id result) {
		if (index == size && size < 3) {
			++size;
		}
		if (index >= 2) {
			keys[2] = keys[1];
		}
		if (index >= 1) {
			keys[1] = keys[0];
		}
		keys[0] = {target, result};
	}

public:
	struct {
		unsigned long long searches = 0, reused = 0, wrong = 0;
	} stats;

	void Clear() { size = 0; }
	void End() {
		Clear();
		mode = Mode::Off;
	}
	void Begin(Id process, Mode requested) {
		Clear();
		owner = process;
		mode = requested;
	}

	bool Active() const { return mode != Mode::Off; }

	template <class Original>
	Id Lookup(Id process, Id nodes, Id front, Id target, Use use, Original original) {
		if (!Active() || use == Use::Bypass || !process || process != owner || !nodes || !front || !target) {
			Clear();
			return original();
		}
		if (nodes != list || front != first) {
			list = nodes;
			first = front;
			Clear();
		}
		++stats.searches;
		unsigned at = 0;
		while (at < size && keys[at].target != target) {
			++at;
		}
		const bool hit = use != Use::Seed && at < size;
		Id result;
		if (hit && mode == Mode::Route) {
			result = keys[at].result;
		} else {
			result = original();
			if (hit && result != keys[at].result) {
				++stats.wrong;
				End();
				return result;
			}
		}
		stats.reused += hit;
		if (use == Use::Insert && !result) {
			Clear();  // Insertion follows immediately after returning null.
		} else {
			Put(at, target, result);
		}
		return result;
	}
};

}  // namespace obng::engine::detection
