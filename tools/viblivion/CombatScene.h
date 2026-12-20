#pragma once

// Included only in the Linux diagnostic overlay. Count the visited objects
// instead of putting a clock around every matrix multiplication.
#include <cstdint>
#include <cstdio>
#include <ctime>
#include "engine/diagnostics/SceneVisits.h"

namespace sceneprobe {
using Tick = unsigned long long;
struct Totals {
	Tick rootNs{}, skinNs{};
	unsigned roots{}, transforms{}, controllers{}, collisions{}, upward{}, shared{}, skin{}, bones{};
	unsigned withCollision{}, withController{}, nested{}, lost{};
};

struct State {
	Totals totals{};
	obng::engine::diagnostics::SceneVisits<std::uintptr_t> seen;
	unsigned depth{};

	void Up(const void* node) {
		using obng::engine::diagnostics::Visit;
		++totals.upward;
		const auto result = seen.Add(reinterpret_cast<std::uintptr_t>(node), totals.roots);
		totals.shared += result == Visit::OtherRoot;
		totals.lost += result == Visit::Overflow;
	}
};

extern thread_local bool mainThread;
extern State data;

inline Tick Now() {
	timespec t{};
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000000000ULL + t.tv_nsec;
}

struct Root {
	Tick start{};
	unsigned collision{}, controller{};
	Root() {
		if (!mainThread) return;
		auto& t = data.totals;
		if (data.depth++) { ++t.nested; return; }
		++t.roots;
		collision = t.collisions;
		controller = t.controllers;
		start = Now();
	}
	~Root() {
		if (!mainThread || --data.depth) return;
		auto& t = data.totals;
		t.rootNs += Now() - start;
		t.withCollision += collision != t.collisions;
		t.withController += controller != t.controllers;
	}
};

inline bool Active() { return mainThread && data.depth; }

inline void World(bool controller, bool collision) {
	++data.totals.transforms;
	data.totals.controllers += controller;
	data.totals.collisions += collision;
}

struct Skin {
	Tick start = Active() ? Now() : 0;
	~Skin() {
		if (!start) return;
		data.totals.skinNs += Now() - start;
		++data.totals.skin;
	}
};

void Step(Tick tick);
void Target(const void* list, bool player);
void Seed(bool detection, const void* event, const void* first, const void* second);
}  // namespace sceneprobe
