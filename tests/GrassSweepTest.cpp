#include <algorithm>
#include <array>
#include <cstdint>

#include "Check.h"
#include "engine/render/GrassSweepLogic.h"

namespace {
using namespace obng::engine::render::grass_sweep;

struct Seeds {
	std::array<Item, 512> rows{};
	Word reads = 0;

	List Fill(Word id, Word n, Word salt = 0) {
		for (Word i = 0; i < n; ++i)
			rows[i] = {i + 1 == n ? 0u : i + 2, i * 0x10000u + salt};
		return {id, n ? 1u : 0u, n, n};
	}

	Item operator()(Word node) {
		++reads;
		return rows.at(node - 1);
	}
};

void Membership() {
	Section("A sweep indexes each list at most once");
	Index index{};
	Seeds seeds;
	auto a = seeds.Fill(1, 200);
	seeds.rows[100].seed = 0xffffffffu;
	index.Begin();
	Check(index.Find(a, 0, seeds) == Answer::Yes, "zero is a seed");
	Check(index.Find(a, 0xffffffffu, seeds) == Answer::Yes, "all bits set");
	Check(index.Find(a, 199 << 16, seeds) == Answer::Yes, "tail");
	Check(index.Find(a, 3, seeds) == Answer::No, "absent");
	Check(seeds.reads == a.count, "one walk");
	auto b = seeds.Fill(2, 200, 1);
	Check(index.Find(b, 0, seeds) == Answer::No && index.Find(b, 1, seeds) == Answer::Yes, "distinct lists");
	Check(index.Find(a, 1, seeds) == Answer::No, "does not read through an old handle");
	index.Begin();
	Check(index.Find(a, 1, seeds) == Answer::Yes, "same handles and count, different sweep");
}

void Writers() {
	Section("Remove, append, and camera reset");
	Seeds seeds;
	Index index{};
	auto a = seeds.Fill(7, 64);
	index.Begin();
	Check(index.Find(a, 1, seeds) == Answer::No, "before an append");
	index.Invalidate(a.id);
	seeds.rows[4].seed = 1;
	Check(index.Find(a, 1, seeds) == Answer::Original, "removal followed by append with reused addresses");
	index.Begin();
	Check(index.Find(a, 1, seeds) == Answer::Yes, "index again on next camera visit");
	auto changed = a;
	--changed.count;
	Check(index.Find(changed, 1, seeds) == Answer::Original, "shrink even when endpoints stay");
	Check(index.Find(a, 1, seeds) == Answer::Original, "do not revive a stale list");
	index.Begin();
	index.Invalidate(7);
	Check(index.Find(a, 1, seeds) == Answer::Yes, "a write before first read needs no snapshot");
	index.Invalidate(10);
	Check(index.Find(a, 1, seeds) == Answer::Yes, "unrelated insertion");
	for (Word* field : {&a.first, &a.last}) {
		index.Begin();
		Check(index.Find(a, 1, seeds) == Answer::Yes, "initial endpoints");
		++*field;
		Check(index.Find(a, 1, seeds) == Answer::Original, "new endpoint");
		--*field;
	}
}

void Refuse() {
	Section("Invalid and oversized lists stay with the game");
	Seeds seeds;
	Index index{};
	index.Begin();
	for (const auto& malformed : {List{}, List{1, 0, 20, 20}, List{1, 1, 0, 20}, List{0, 1, 20, 20},
	                              List{1, 1, 20, 100000}, List{1, 1, 1, 1}})
		Check(index.Find(malformed, 0, seeds) == Answer::Original, "invalid header or short list");
	Check(seeds.reads == 0, "no read");
	auto a = seeds.Fill(1, 100);
	seeds.rows[42].next = 0;
	Check(index.Find(a, 0, seeds) == Answer::Original, "short chain, even for an early hit");
	Check(index.Find(a, 10, seeds) == Answer::Original && seeds.reads == 43, "partial index never used");
	index.Begin();
	a = seeds.Fill(1, 100);
	seeds.rows[99].next = 1;
	Check(index.Find(a, 3, seeds) == Answer::Original, "bounded cycle");
	index.Begin();
	a = seeds.Fill(1, 100);
	a.last = 51;
	Check(index.Find(a, 3, seeds) == Answer::Original, "inconsistent tail");
}

void Stress() {
	Section("Exact membership under hash collisions and exhaustion");
	Seeds seeds;
	Index index{};
	bool exact = true;
	Word original = 0, served = 0;
	for (Word sweep = 0; sweep < 64; ++sweep) {
		index.Begin();
		for (Word id = 1; id <= 180; ++id) {
			auto list = seeds.Fill(id * 256, id % 120 + 40);
			Word state = id * 73 + sweep;
			for (Word i = 0; i < list.count; ++i) {
				state = state * 1664525u + 1013904223u;
				seeds.rows[i].seed = state & 0x7fffu;
			}
			for (Word i = 0; i < 10; ++i) {
				const Word query = i < 5 ? seeds.rows[i].seed : sweep * 100 + i;
				const Answer a = index.Find(list, query, seeds);
				if (a == Answer::Original) {
					++original;
					continue;
				}
				++served;
				bool expected = false;
				for (Word k = 0; k < list.count; ++k)
					expected |= seeds.rows[k].seed == query;
				exact &= (a == Answer::Yes) == expected;
			}
		}
	}
	Check(exact && served > 30000 && original > 0, "every non-refusal equals the list walk");
}
}  // namespace

int main() {
	Membership();
	Writers();
	Refuse();
	Stress();
	return Failures();
}
