#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "engine/world/PathPollLogic.h"

namespace obng::plugin::path_builder {
using engine::path_poll::Handle;
using engine::path_poll::State;

// 1.2.416, independently named in PC1.2.1 ProcessLists and PathBuilder.
// UpdateProcessLists 0x00678510 reads the manager at 0x00678516, calls
// the builder at 0x0067852A and finishes through UpdateHighList at
// 0x00678677. The same manager is initialized at 0x0068307B.
constexpr Handle kManager = 0x00B3BF80, kUpdate = 0x00683420;
constexpr Handle kHighSite = 0x00678677, kHigh = 0x00677EC0;
constexpr std::uint8_t kUpdateEntry[] = {0x56, 0x8B, 0xF1, 0xB9, 0, 0xC0, 0xB3, 0};
constexpr std::uint8_t kCurrentTest[] = {0x83, 0x7E, 0x40, 0};

// 0x00682ACA sums these counts. PathBuilder.h has maps at +10/+20
// and a current path at +40, also tested at 0x0068342D. Loader status
// and worker at +08/+0C agree with BackgroundLoader and 0x0042FC20.
// The worker's completion count is tested at 0x0042FC57..60 and the
// same semaphore used by 0x0042FBF8. No opaque objects in the logic.
struct Layout {
	Handle pad[2], status, worker, skip[3], high, rest[3], regular, gap[4], current;
};
struct Worker {
	Handle pad[11];
	std::int32_t completed;
};
static_assert(offsetof(Layout, status) == 8 && offsetof(Layout, worker) == 0x0C);
static_assert(offsetof(Layout, high) == 0x1C && offsetof(Layout, regular) == 0x2C);
static_assert(offsetof(Layout, current) == 0x40 && sizeof(Layout) == 0x44);
static_assert(offsetof(Worker, completed) == 0x2C && sizeof(Worker) == 0x30);

inline Handle Field(Handle base, std::size_t offset) {
	Handle value;
	std::memcpy(&value, reinterpret_cast<const void*>(base + offset), sizeof(value));
	return value;
}

inline State Read(Handle base) {
	return {Field(base, offsetof(Layout, high)), Field(base, offsetof(Layout, regular)),
	        Field(base, offsetof(Layout, current)), Field(base, offsetof(Layout, status)),
	        Field(base, offsetof(Layout, worker))};
}

struct Port {
	Handle Manager() const { return Field(kManager, 0); }
	State Queues(Handle manager) const { return Read(manager); }

	bool Completed(Handle worker) const {
		auto* const count = reinterpret_cast<const volatile std::int32_t*>(worker + offsetof(Worker, completed));
		return *count > 0;
	}

	void High(Handle process, Handle delta, Handle sleeping) const {
		using Fn = void(__thiscall*)(void*, Handle, Handle);
		reinterpret_cast<Fn>(kHigh)(reinterpret_cast<void*>(process), delta, sleeping);
	}

	void Update(Handle manager) const {
		using Fn = void(__thiscall*)(void*);
		reinterpret_cast<Fn>(kUpdate)(reinterpret_cast<void*>(manager));
	}
};

template <class Verify>
bool Compatible(Verify verify) {
	constexpr std::uint8_t setup[] = {0x8B, 0x0D, 0x80, 0xBF, 0xB3, 0, 0x85, 0xC9};
	constexpr std::uint8_t first[] = {0xE8, 0xF1, 0xAE, 0, 0};
	constexpr std::uint8_t poll[] = {0x6A, 0, 0x6A, 1, 0xE8, 0x97, 0x5A, 0xE1, 0xFF, 0x83, 0xC4, 8,
	                                 0x6A, 0, 0x8B, 0xCE, 0xE8, 0xCB, 0xC7, 0xDA, 0xFF};
	constexpr std::uint8_t loader[] = {0x56, 0x8B, 0xF1, 0x85, 0xF6, 0x75, 6};
	constexpr std::uint8_t acquire[] = {0x8B, 0x41, 0x0C, 0x85, 0xC0, 0x74, 0x1F, 0x56, 0x8D, 0x70, 0x2C};
	constexpr std::uint8_t ready[] = {0x8B, 0x46, 0x0C, 0x83, 0xC0, 0x2C, 0x83, 0x38, 0, 0x7E, 0x17};
	constexpr std::uint8_t high[] = {0x83, 0xEC, 0x24, 0x55, 0x8B, 0xE9};
	constexpr std::uint8_t site[] = {0xE8, 0x44, 0xF8, 0xFF, 0xFF};
	return verify(0x00678516, setup, sizeof(setup)) && verify(0x0067852A, first, sizeof(first)) &&
	       verify(kUpdate, kUpdateEntry, sizeof(kUpdateEntry)) && verify(kUpdate + 13, kCurrentTest, sizeof(kCurrentTest)) &&
	       verify(kUpdate + 32, poll, sizeof(poll)) && verify(0x0042FC57, ready, sizeof(ready)) &&
	       verify(0x0042FC20, loader, sizeof(loader)) && verify(0x0042FBF0, acquire, sizeof(acquire)) &&
	       verify(kHigh, high, sizeof(high)) && verify(kHighSite, site, sizeof(site));
}
}  // namespace obng::plugin::path_builder
