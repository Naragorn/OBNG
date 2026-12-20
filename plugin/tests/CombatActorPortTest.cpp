#include "CombatActorPort.h"

#include <cassert>

int main() {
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
