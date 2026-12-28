#include <fstream>
#include <limits>
#include <memory>
#include <thread>
#include <vector>

#include "Check.h"
#include "engine/render/GrassEmpty.h"
#include "engine/render/GrassPlacementFile.h"

namespace {
using namespace obng::engine::render::grass_cache;

Patch Example(Word seed = 12, Word blades = 2) {
	Patch p{};
	p.key = {0x2141, 0x3008, seed, -13, 21, 2, 2, 80, {-53248, 86016, 0}, 42, 1, 0, 7, 30, -99, 0, 55, {}};
	for (Word i = 0; i < p.key.density.size(); ++i) {
		p.key.density[i] = float(i) / 10;
		p.after[i] = p.key.density[i] * 2;
	}
	p.count = blades;
	for (Word i = 0; i < blades; ++i) {
		p.positions[i] = {-53248.25f + i, 86016.125f + i, float(seed) + i};
		p.shades[i] = 0.125f * (i % 8);
	}
	return p;
}

bool Exact(const Patch& a, const Patch& b) {
	return Same(a.key, b.key) && a.count == b.count && a.after == b.after &&
	       !std::memcmp(a.positions, b.positions, a.count * sizeof(Point)) &&
	       !std::memcmp(a.shades, b.shades, a.count * sizeof(float));
}

void Requests() {
	Section("The first positive submission wins");
	Table<1, 2> cache;
	Patch first = Example(), out{};
	Check(!cache.Find(first.key, out), "cold miss");
	Check(cache.Keep(first), "first capture");
	auto later = first;
	later.positions[0].z += 100;
	Check(!cache.Keep(later) && cache.Find(first.key, out) && Exact(out, first), "do not replace a successful roll");
	auto grid = first.key.density;
	int calls = 0;
	Replay(out, grid.data(), [&](const Point* xyz, const float* colours, Word count) {
		++calls;
		Check(grid == first.after, "all nine mutated weights restored before submission");
		Check(count == first.count && !std::memcmp(xyz, first.positions, count * sizeof(Point)) &&
		      !std::memcmp(colours, first.shades, count * sizeof(float)), "zero error on count, coordinates and shades");
	});
	Check(calls == 1, "one hit submits once");
	bool allMiss = true;
	for (std::size_t byte = 0; byte < sizeof(Key); ++byte) {
		out.key = first.key;
		reinterpret_cast<Byte*>(&out.key)[byte] ^= 1;
		allMiss &= !cache.Find(out.key, out);
	}
	Check(allMiss, "every key byte participates, including the grid, LAND, water, slope and grass settings");
	out.key = first.key;
	Check(cache.Find(out.key, out) && Exact(first, out), "the caller can reuse scratch storage");
	Check(cache.Keep(Example(13)) && cache.Keep(Example(14)) && !cache.Find(first.key, out), "bounded FIFO eviction");
	Word n = 0;
	Check(cache.Snapshot([&](const Patch& patch) {
		Patch copy;
		return patch.key.seed == ++n + 12 && cache.Find(patch.key, copy) && Exact(patch, copy);
	}) && n == 2, "snapshot in eviction order, callback outside lock");
	Check(!cache.Snapshot([](const Patch&) { return false; }) && cache.Find(Example(14).key, out), "writer abort releases guard");
}

void Refuse() {
	Section("Unsupported records fall through to the game");
	Table<2> cache;
	const float nan = std::numeric_limits<float>::quiet_NaN();
	auto refuses = [&](auto damage) {
		auto p = Example();
		damage(p);
		return !cache.Keep(p);
	};
	Check(refuses([](Patch& p) { p.count = 0; }) && refuses([](Patch& p) { p.count = kBlades + 1; }), "empty and oversize rolls");
	Check(refuses([](Patch& p) { p.key.land = 0xff000123; }) && refuses([](Patch& p) { p.key.kind = 0; }), "unstable or missing forms");
	Check(refuses([](Patch& p) { p.key.evaluation = 3; }) && refuses([](Patch& p) { p.key.quadrant = 4; }), "unknown layout");
	Check(refuses([&](Patch& p) { p.key.waterLevel = nan; }) && refuses([](Patch& p) { p.key.spacing = 0; }), "invalid water or spacing");
	Check(refuses([&](Patch& p) { p.after[8] = nan; }) && refuses([](Patch& p) { p.key.density[2] = -1; }), "invalid input or output grid");
	Check(refuses([&](Patch& p) { p.positions[1].z = nan; }) && refuses([](Patch& p) { p.positions[1].x += 600; }) &&
	      refuses([&](Patch& p) { p.shades[1] = nan; }), "bad coordinates or shade");
	Check(cache.Keep(Example()), "a refused roll cannot poison a later success");
}

void Persistence() {
	Section("Compact snapshot, all records validated before use");
	Table<1, 2> target;
	Patch a = Example(11, 1), b = Example(12, kBlades), out;
	constexpr std::uint64_t profile = 0x1122334455667788ull;
	constexpr auto size = sizeof(Header) + 2 * kFixed + 16 * (1 + kBlades);
	std::array<Byte, size> bytes{};
	Writer writer(bytes);
	Check(writer.Finish(profile).empty(), "no empty publication");
	Check(writer.Add(a) && writer.Add(b) && !writer.Add(a), "one and 64 fit exactly, extra rejected");
	auto used = writer.Finish(profile);
	Check(used.size() == size, "unused tails omitted");
	Check(!Restore(used, profile + 1, target), "different mod profile discarded");
	bool truncated = true;
	for (std::size_t n = 0; n < size; ++n) truncated &= Restore(used.first(n), profile, target) == 0;
	Check(truncated, "reject every truncation");
	auto broken = bytes;
	broken[0] ^= 1;
	Check(!Restore(broken, profile, target), "wrong magic");
	broken = bytes;
	broken.back() ^= 1;
	Check(!Restore(broken, profile, target), "payload corruption");
	for (Word count : {0u, 1u, kBlades + 1, 0xffffffffu}) {
		broken = bytes;
		constexpr auto offset = sizeof(Header) + kFixed + 16 + offsetof(Patch, count);
		std::memcpy(broken.data() + offset, &count, sizeof(count));
		Word checksum = Checksum(View(broken).subspan(sizeof(Header)));
		std::memcpy(broken.data() + offsetof(Header, checksum), &checksum, sizeof(checksum));
		Check(!Restore(broken, profile, target) && !target.Find(a.key, out), "bad second record with correct checksum, no partial cache");
	}
	Check(Restore(used, profile, target) == 2 && target.Find(a.key, out) && Exact(a, out) &&
	      target.Find(b.key, out) && Exact(b, out), "bit-exact round trip including maximum count");
}

void Concurrent() {
	Section("Snapshot worker and placement can overlap");
	Table<8> cache;
	std::atomic<bool> done{false}, ready{false};
	bool exact = true;
	cache.Keep(Example(1));
	std::thread worker([&] {
		do {
			cache.Snapshot([&](const Patch& patch) {
				exact &= Exact(Example(patch.key.seed), patch);
				return true;
			});
			ready.store(true);
		} while (!done.load());
	});
	while (!ready.load()) std::this_thread::yield();
	for (Word i = 2; i < 20002; ++i) cache.Keep(Example(i));
	done.store(true);
	worker.join();
	Check(exact, "no torn patches while buckets are replaced");
}

// Optional real game captures. Compare against the serialized original submissions,
// including mutations made by CreateGrass before each AddGrass call.
bool VerifyCapture(const char* path) {
	namespace empty = obng::engine::render::grass_empty;
	std::ifstream stream(path, std::ios::binary | std::ios::ate);
	if (!stream || stream.tellg() > std::streamoff(sizeof(Header) + Table<>::capacity * sizeof(Patch))) return false;
	stream.seekg(0);
	std::vector<Byte> bytes(std::istreambuf_iterator<char>{stream}, std::istreambuf_iterator<char>{});
	if (bytes.size() < sizeof(Header)) return false;
	Header h;
	std::memcpy(&h, bytes.data(), sizeof(h));
	auto cache = std::make_unique<Table<>>();
	if (Restore(bytes, h.profile + 1, *cache) || Restore(bytes, h.profile, *cache) != h.count) return false;
	View content = View(bytes).subspan(sizeof(Header));
	Word blades = 0, calls = 0, changed = 0;
	while (!content.empty()) {
		Patch input, out;
		if (!Next(content, input) || !cache->Find(input.key, out)) return false;
		// A genuine positive submission must never qualify for the empty fast path.
		const auto& key = input.key;
		if (empty::AllZero(key.density) && empty::Bounded(key.evaluation, key.minimum, key.spacing, 0x037f)) return false;
		float grid[9];
		std::memcpy(grid, input.key.density.data(), sizeof(grid));
		bool equal = false;
		Replay(out, grid, [&](const Point* xyz, const float* colours, Word count) {
			++calls;
			equal = count == input.count && !std::memcmp(grid, input.after.data(), sizeof(grid))
				&& !std::memcmp(xyz, input.positions, count * sizeof(Point))
				&& !std::memcmp(colours, input.shades, count * sizeof(float));
			changed += input.key.density != input.after;
			blades += count;
		});
		if (!equal) return false;
	}
	if (calls != h.count) return false;
	std::vector<Byte> saved(bytes.size());
	Writer writer(saved);
	if (!cache->Snapshot([&](const Patch& patch) { return writer.Add(patch); }) ||
	    writer.Finish(h.profile).size() != saved.size() || saved != bytes) return false;
	std::printf("%s %u calls %u blades %u changed grids, zero differences\n", path, calls, blades, changed);
	return true;
}
}  // namespace

int main(int argc, char** argv) {
	Requests();
	Refuse();
	Persistence();
	Concurrent();
	for (int i = 1; i < argc; ++i) Check(VerifyCapture(argv[i]), "real snapshot replay and serialization");
	return Failures();
}
