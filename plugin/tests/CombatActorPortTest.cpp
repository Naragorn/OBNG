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

void TestScriptTags() {
	using namespace obng::plugin;
	const std::uint32_t slot[] = {42, 0x1000, 0x2000, 0x3000, 0, 0x4000};
	auto word = [](std::uint32_t p) {
		assert((p & 0xFFF) == 12);
		return p >> 12;
	};
	auto runner = ReadScriptContext(ScriptEntry::Runner, slot, word);
	assert(runner.script == 1 && runner.owner == 2);
	auto command = ReadScriptContext(ScriptEntry::Command, slot, word);
	assert(command.script == 4 && command.owner == 3);
	const std::uint32_t empty[6]{};
	auto none = ReadScriptContext(ScriptEntry::Command, empty, word);
	assert(!none.script && !none.owner);
	auto other = ReadScriptContext(ScriptEntry::Other, slot, word);
	assert(!other.script && !other.owner);
}

int main() {
	TestScriptTags();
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
