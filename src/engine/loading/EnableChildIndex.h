#pragma once
#include <cstdint>
#include <unordered_map>
#include <unordered_set>

namespace obng::engine::children {
using Id = std::uint32_t;
struct Node {
	Id child, next;
	bool operator==(const Node&) const = default;
};
static_assert(sizeof(Node) == 8);
enum class Decision { Original, Present, Insert };

// Owned by one CompileFiles invocation. The original list is authoritative.
// Seed lazily, then only commit a new member after the game's AddHead.
class Index {
	struct List {
		Node head{};
		std::unordered_set<Id> members;
	};
	std::unordered_map<Id,List> lists_;

public:
	template<class Read>
	Decision Plan(Id head, Id child, Read read) {
		if (!head || !child) return Decision::Original;
		const Node current = read(head);
		auto [it, fresh] = lists_.try_emplace(head);
		auto& list = it->second;
		if (fresh || current != list.head) {
			list.members.clear();
			list.head = current;
			Node n = current;
			while (n.child || n.next) {
				if (!n.child || !list.members.insert(n.child).second) {
					Forget(head);
					return Decision::Original;
				}
				if (!n.next) break;
				n = read(n.next);
			}
		}
		return list.members.contains(child) ? Decision::Present : Decision::Insert;
	}

	void Applied(Id head, Id child, Node current) {
		auto it = lists_.find(head);
		if (it == lists_.end()) return;
		if (current.child != child) {
			Forget(head);
			return;
		}
		it->second.members.insert(child);
		it->second.head = current;
	}

	void Forget(Id head) { lists_.erase(head); }
};
}  // namespace obng::engine::children
