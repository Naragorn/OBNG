#include "CombatActorPort.h"

#include <cassert>
#include <cstring>

void TestNestedScript() {
	using namespace obng::plugin;
	CombatContext current;
	{
		CombatScope outer(current, {1, 2});
		assert(current.script == 1 && current.owner == 2);
		{
			CombatScope child(current, {3, 4});
			assert(current.script == 3 && current.owner == 4);
		}
		assert(current.script == 1 && current.owner == 2);
	}
	assert(!current.script && !current.owner);
	double result;
	const std::uint32_t pair[] = {0xff123456, 0x12345678};
	std::memcpy(&result, pair, sizeof(result));
	assert(PlacedReference(&result) == pair[0] && PlacedReference(nullptr) == 0);
	char name[6];
	CombatName(name, "A\tB\nCDEF");
	assert(!std::strcmp(name, "A B C"));
	CombatName(name, nullptr);
	assert(!*name);
}

int main() {
	TestNestedScript();
	auto read = [](std::uint32_t slot) -> std::uint32_t {
		if (slot == 0x101c) return 0x2000;
		if (slot == 0x100c) return 0xff000123;
		if (slot == 0x200c) return 0x2c000456;
		assert(slot == 0x301c || slot == 0x300c);
		return 0;
	};
	const auto id = obng::plugin::ReadClassicActor(0x1000, read);
	assert(id.ref == 0xff000123 && id.base == 0x2c000456);
	assert(!obng::plugin::ReadClassicActor(0, read).ref);
	assert(!obng::plugin::ReadClassicActor(0x3000, read).base);
}
