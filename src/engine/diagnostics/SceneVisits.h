#pragma once

// Diagnostic only. Distinguish another root's visit from a second traversal
// in the same root. Handles are labels and are never dereferenced.
namespace obng { namespace engine { namespace diagnostics {
enum class Visit { Local, OtherRoot, Overflow };

template <typename Id, unsigned Capacity = 32768, typename Generation = unsigned>
class SceneVisits {
	static_assert(Capacity && !(Capacity & (Capacity - 1)), "power of two");
	struct Entry {
		Id id;
		unsigned root;
		Generation frame;
	};
	Entry table[Capacity]{};
	Generation frame{1};

public:
	void Reset() {
		if (++frame) return;
		for (auto& item : table) item.frame = 0;
		frame = 1;
	}

	Visit Add(Id node, unsigned root) {
		if (!node) return Visit::Overflow;
		const unsigned hash = static_cast<unsigned>((node >> 4) ^ (node >> 17)) * 2654435761u;
		const unsigned start = hash ^ (hash >> 16);
		for (unsigned i = 0; i < Capacity; ++i) {
			auto& e = table[(start + i) & (Capacity - 1)];
			if (e.frame != frame) {
				e = {node, root, frame};
				return Visit::Local;
			}
			if (e.id != node) continue;
			if (root == e.root) return Visit::Local;
			e.root = root;
			return Visit::OtherRoot;
		}
		return Visit::Overflow;
	}
};
}}}  // namespace obng::engine::diagnostics
