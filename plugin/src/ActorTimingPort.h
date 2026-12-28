#pragma once

// Instrument the engine port only for requested diagnostics.
#include <windows.h>
#include <cstdint>
#include <cstring>

#include "engine/scene/SceneUpdate.h"

namespace obng::plugin::actor_stats {
namespace su = engine::scene::scene_update;
namespace eng = su::engine;

// The engine port with the geometry bounds timed (QueryPerformanceCounter
// around each, about 20 ns a read; 15-25 geometries an actor).
struct TimedPort : eng::Port {
	explicit TimedPort(bool check) : watchWrites(check) {}
	const bool watchWrites;
	std::int64_t geometryTicks = 0;
	std::int64_t geometryCalls = 0;
	std::int64_t collisionTicks = 0;
	std::int64_t collisionCalls = 0;
	std::int64_t controllerTicks = 0;
	std::int64_t controllerCalls = 0;
	// Counted, not timed: a clock read per call would cost more than the
	// calls (250 controller walks an armoured actor; run 20261109-191706
	// timed them once: 32-37 us with the clock's own 10 us inside).
	// With [Probe] CollisionWrites: the node's local and world transform
	// before and after the collision object's update, compared.
	std::uint32_t collisionWrote = 0;
	void AfterWorldData(su::Handle h) {
		if (eng::Dword(h, eng::kCollisionObjectOffset) == 0) {
			return;  // the engine port does nothing without one
		}
		++collisionCalls;
		if (!watchWrites) {
			eng::Port::AfterWorldData(h);
			return;
		}
		constexpr std::uint32_t kBoth = eng::kWorldTransformOffset + sizeof(su::Transform) - eng::kLocalTransformOffset;
		std::uint8_t before[kBoth];
		const void* transforms = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(h + eng::kLocalTransformOffset));
		std::memcpy(before, transforms, kBoth);
		eng::Port::AfterWorldData(h);
		if (std::memcmp(before, transforms, kBoth) != 0) {
			++collisionWrote;
		}
	}
	// What the walks find, counted: list nodes read, property updates and
	// chain controllers fired (reusing the tick fields as plain counts).
	void UpdateObjectControllers(su::Handle h, float time) {
		++controllerCalls;
		for (su::Handle node = eng::Dword(h, eng::kPropertyListOffset); node != 0; node = eng::Dword(node, 0)) {
			++collisionTicks;  // list nodes
			const su::Handle item = eng::Dword(node, 8);
			if (item != 0 && eng::Dword(item, eng::kControllerOffset) != 0) {
				++controllerTicks;  // fired
			}
		}
		for (su::Handle c = eng::Dword(h, eng::kControllerOffset); c != 0; c = eng::Dword(c, 0x34)) {
			++controllerTicks;
		}
		eng::Port::UpdateObjectControllers(h, time);
	}
	void GeometryBoundSelf(su::Handle h) {
		LARGE_INTEGER a;
		LARGE_INTEGER b;
		QueryPerformanceCounter(&a);
		eng::Port::GeometryBoundSelf(h);
		QueryPerformanceCounter(&b);
		geometryTicks += b.QuadPart - a.QuadPart;
		++geometryCalls;
	}
};

}  // namespace obng::plugin::actor_stats
