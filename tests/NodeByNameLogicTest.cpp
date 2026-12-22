// The search of a model's nodes by name ([Route] NodeByName, src/engine/scene/NodeByNameLogic.h) against the
// original's walk, over fixed edges and random trees.
#include "Check.h"
#include "engine/scene/NodeByNameLogic.h"

#include <cstdint>
#include <cstring>
#include <random>
#include <string>
#include <vector>

using namespace obng::engine::scene;
using node_by_name::Handle;
using node_by_name::Kind;

namespace {

struct Object {
	Kind kind = Kind::Node;
	const char* name = nullptr;
	std::vector<Handle> slots;
};

struct FakePort {
	std::vector<Object> all{1};  // handle 0 is none
	std::vector<Handle> asked;   // the objects asked through their own function

	Kind KindOf(Handle h) const { return all[h].kind; }
	const char* Name(Handle h) const { return all[h].name; }
	std::uint32_t Slots(Handle h) const { return static_cast<std::uint32_t>(all[h].slots.size()); }
	Handle Child(Handle h, std::uint32_t i) const { return all[h].slots[i]; }
	Handle Ask(Handle h, const char* name) {
		asked.push_back(h);
		return all[h].name != nullptr && name != nullptr && std::strcmp(all[h].name, name) == 0 ? h : 0;
	}
	Handle Add(Kind kind, const char* name, Handle parent) {
		all.push_back({kind, name, {}});
		const Handle h = static_cast<Handle>(all.size() - 1);
		if (parent != 0) {
			all[parent].slots.push_back(h);
		}
		return h;
	}
};

// Read 0x0070AC00 and 0x007073F0: the object's own name, then every filled slot in order.
Handle Original(const FakePort& p, Handle h, const char* name) {
	if (name != nullptr && p.Name(h) != nullptr && std::strcmp(p.Name(h), name) == 0) {
		return h;
	}
	if (p.KindOf(h) != Kind::Node) {
		return 0;
	}
	for (Handle c : p.all[h].slots) {
		if (const Handle found = c != 0 ? Original(p, c, name) : 0) {
			return found;
		}
	}
	return 0;
}

}  // namespace

int main() {
	Section("Names");
	using node_by_name::SameName;
	Check(SameName("Bip01 Head", "Bip01 Head"), "the same");
	Check(!SameName("Bip01 Head", "Bip01 Hear") && !SameName("Bip01 Head", "Bip01 Head1") && !SameName("Bip01 Head1", "Bip01 Head"), "another end, longer, shorter");
	Check(!SameName("Bip01 Head", "bip01 head"), "case counts, as in the original");
	Check(SameName("", "") && !SameName("", "a") && !SameName("a", ""), "empty names");
	Check(!SameName("\xE4", "\x64"), "bytes above 127");
	bool all = true;
	alignas(16) char a[64], b[64];
	for (int at = 0; at < 8; ++at) {
		for (int length = 0; length < 20; ++length) {
			std::memset(a, 0x11, sizeof(a));
			std::memset(b, 0x22, sizeof(b));  // what follows the end differs
			std::memset(a + at, 'x', length);
			std::memset(b + 1, 'x', length);
			a[at + length] = b[1 + length] = 0;
			all = all && SameName(a + at, b + 1);
			if (length > 0) {
				a[at + length - 1] = 'y';
				all = all && !SameName(a + at, b + 1);
			}
		}
	}
	Check(all, "every length and place, whatever lies behind the end");

	Section("The walk's edges");
	FakePort p;
	const Handle root = p.Add(Kind::Node, "Scene Root", 0);
	const Handle first = p.Add(Kind::Node, nullptr, root);
	p.all[root].slots.push_back(0);
	const Handle deep = p.Add(Kind::Leaf, "Bip01 Head", first);
	const Handle later = p.Add(Kind::Node, "Bip01 Head", root);
	const Handle other = p.Add(Kind::Other, "Odd", root);
	Check(node_by_name::Find(p, root, "Scene Root") == root, "the asked object itself");
	Check(node_by_name::Find(p, root, "Bip01 Head") == deep && deep != later, "the first in the original's order, not the shallowest");
	Check(node_by_name::Find(p, later, "Bip01 Head") == later, "from the node that was asked");
	Check(p.asked.empty(), "found before the odd object: it is not asked");
	Check(node_by_name::Find(p, root, "Odd") == other && p.asked == std::vector<Handle>{other}, "an object with its own search is asked");
	Check(node_by_name::Find(p, root, "nothing") == 0, "nothing found");
	Check(node_by_name::Find(p, root, nullptr) == 0, "no name");

	Section("Random trees");
	const char* names[] = {"Bip01", "Bip01 Head", "Bip01 Spine", "Bip01 Spine1", "Bip01 Spine2", "", "Weapon", nullptr};
	std::mt19937 random(20261222);
	int differ = 0, found = 0;
	for (int tree = 0; tree < 2000; ++tree) {
		FakePort t;
		std::vector<Handle> nodes{t.Add(Kind::Node, names[random() % 8], 0)};
		for (int i = 0; i < 60; ++i) {
			const Handle parent = nodes[random() % nodes.size()];
			const Kind kind = random() % 8 == 0 ? Kind::Other : random() % 3 == 0 ? Kind::Leaf : Kind::Node;
			const Handle h = t.Add(kind, names[random() % 8], parent);
			if (kind == Kind::Node) {
				nodes.push_back(h);
			}
			if (random() % 5 == 0) {
				t.all[parent].slots.push_back(0);
			}
		}
		for (const char* name : names) {
			const Handle from = nodes[random() % nodes.size()];
			const Handle want = Original(t, from, name);
			differ += node_by_name::Find(t, from, name) != want;
			found += want != 0;
		}
	}
	Check(differ == 0 && found > 1000, "16000 searches give the original's object");
	return Failures();
}
