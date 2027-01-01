// The decisions of [Route] CellAttachOnce (src/engine/world/CellAttachOnceLogic.h).
#include "engine/world/CellAttachOnceLogic.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>

namespace cao = obng::engine::world::cell_attach_once;
namespace su = obng::engine::scene::scene_update;

namespace {

int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

void Modes() {
	Check(cao::ModeOf(0) == cao::Mode::Off && cao::ModeOf(1) == cao::Mode::Route && cao::ModeOf(2) == cao::Mode::Check, "0 off, 1 route, 2 check");
	Check(cao::ModeOf(7) == cao::Mode::Off && cao::ModeOf(-1) == cao::Mode::Off, "another number is off");
}

void OwedRoots() {
	cao::Owed owed;
	Check(owed.Take() == 0, "nothing owed at first");
	Check(owed.Keep(10) && owed.Keep(20) && owed.Keep(30) && owed.Size() == 3, "three roots kept");
	Check(owed.Keep(20) && owed.Size() == 3, "a root is kept once");
	Check(owed.Has(10) && owed.Has(30) && !owed.Has(99) && !owed.Has(0), "which roots are owed");
	owed.Paid(10);
	owed.Paid(99);
	Check(!owed.Has(10), "a paid root is owed no more");
	Check(owed.Size() == 2, "a paid root goes, an unknown one changes nothing");
	const cao::Handle a = owed.Take(), b = owed.Take();
	Check(a + b == 50 && a != b && owed.Take() == 0, "the others are handed out, each once");
	for (std::uint32_t i = 1; i <= cao::Owed::kMost; ++i) {
		owed.Keep(i);
	}
	Check(!owed.Keep(1000) && owed.Keep(5), "no room for one more, a kept one still counts as kept");
}

su::Transform Turned(float angle, float x, float y, float z, float scale) {
	const float c = std::cos(angle), s = std::sin(angle);
	return {{c, -s, 0, s, c, 0, 0, 0, 1}, {x, y, z}, scale};
}

void Places() {
	const su::Transform parent = Turned(0.0f, 65536.0f, -40960.0f, 0.0f, 1.0f), local = Turned(1.1f, 812.5f, 1033.25f, 164.0f, 1.25f);
	su::Transform world;
	su::Compose(parent, local, world);
	Check(cao::InPlace(world, world), "a node where its parent puts it is in place");
	su::Transform off = world;
	off.pos[2] += 0.01f;
	Check(cao::InPlace(world, off), "within the rounding");
	off.pos[2] += 0.1f;
	Check(!cao::InPlace(world, off), "a tenth of a unit is not in place");
	off = world;
	off.rot[1] += 0.001f;
	Check(!cao::InPlace(world, off), "turned");
	off = world;
	off.scale = 1.0f;
	Check(!cao::InPlace(world, off), "another scale");
	off = world;
	off.pos[0] = std::numeric_limits<float>::quiet_NaN();
	Check(!cao::InPlace(world, off) && !cao::InPlace(off, world), "no number is never in place");
	Check(!cao::InPlace(world, su::Transform{}), "a node never updated is not in place");
}

void Below() {
	// 1 <- 2 <- 3, 4 alone, 5 below itself (a broken tree must end).
	const auto parentOf = [](cao::Handle node) -> cao::Handle { return node == 3 ? 2 : node == 2 ? 1 : node == 5 ? 5 : 0; };
	Check(cao::Under(3, 1, parentOf) && cao::Under(2, 1, parentOf), "below the root, one and two levels");
	Check(!cao::Under(1, 1, parentOf) && !cao::Under(4, 1, parentOf), "the root itself and a loose node are not");
	Check(!cao::Under(5, 1, parentOf) && !cao::Under(0, 1, parentOf) && !cao::Under(4, 0, parentOf), "a ring, nothing, and no root");
}

}  // namespace

int main() {
	Modes();
	OwedRoots();
	Places();
	Below();
	std::printf("%d failures\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
