// The pack of a volatile geometry left out (src/engine/render/GeometryPackLogic.h): what an entry of a declaration
// reads, every reason to pack, the comparison byte by byte, the check's comparison, and a model of packs, ring and own
// buffers in which every draw must find the bytes the engine's pack would have made.

#include "Check.h"
#include "engine/render/GeometryPackLogic.h"

#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

namespace gp = obng::engine::render::geometry_pack;
using gp::Verdict;
using obng::engine::render::volatile_pack::kCreditToOwn;
using obng::engine::render::volatile_pack::kRepackPrice;

namespace {

bool g_ok = true;

void Need(bool condition) {
	g_ok = g_ok && condition;
}

void Done(const char* what) {
	Check(g_ok, what);
	g_ok = true;
}

void Entries() {
	const gp::Arrays a{1000, 2000, 3000, 4000, 2, 100, 60};
	const auto is = [&a](std::int32_t selector, gp::Handle address, std::uint32_t size) {
		const gp::EntrySource s = gp::SourceOf(selector, a);
		return s.kind == gp::Source::Array && s.address == address && s.size == size;
	};
	Need(is(0, 1000, 720));
	Need(is(3, 2000, 720));
	Need(is(4, 3000, 960));
	Need(is(5, 4000, 480));
	Need(is(6, 4800, 480));
	Need(is(14, 3200, 720));
	Need(is(13, 4400, 720));
	for (const std::int32_t nothing : {-1, 1, 2, 7, 12}) {
		Need(gp::SourceOf(nothing, a).kind == gp::Source::Nothing);
	}
	for (const std::int32_t unknown : {15, 16, 1000}) {
		Need(gp::SourceOf(unknown, a).kind == gp::Source::Unknown);
	}
	const gp::EntrySource extra = gp::SourceOf(static_cast<std::int32_t>(0x80000003u), a);
	Need(extra.kind == gp::Source::Extra && extra.index == 3);
	const gp::Arrays none{1000, 0, 0, 0, 1, 100, 100};
	for (const std::int32_t missing : {3, 4, 5, 13, 14}) {
		Need(gp::SourceOf(missing, none).kind == gp::Source::Nothing);
	}
}

struct Geometry {
	std::vector<unsigned char> positions, colours, indices;
	gp::Handle base = 0;
	gp::Handle declaration = 7;
	std::uint32_t active = 0;

	gp::Sources Read() const {
		gp::Sources s;
		s.shape.data = base;
		s.shape.declaration = declaration;
		s.shape.device = declaration + 1;
		s.shape.streams = 1;
		s.shape.vertices = static_cast<std::uint32_t>(positions.size() / 12);
		s.shape.activeVertices = active != 0 ? active : s.shape.vertices;
		s.Add({base + 1, indices.data(), static_cast<std::uint32_t>(indices.size())});
		s.AddEntry({base + 2, positions.data(), s.shape.activeVertices * 12}, {0, 0, 12});
		s.AddEntry({base + 3, colours.data(), s.shape.activeVertices * 16}, {0, 12, 16});
		return s;
	}
	gp::Header Head() const {
		gp::Header h;
		h.declaration = declaration;
		h.device = declaration + 1;
		h.positions = base + 2;
		h.colours = base + 3;
		h.vertices = static_cast<std::uint32_t>(positions.size() / 12);
		h.activeVertices = active != 0 ? active : h.vertices;
		h.triangles[2] = base + 1;
		return h;
	}
};

Geometry Random(std::mt19937& random, gp::Handle base) {
	Geometry g;
	g.base = base;
	const std::size_t vertices = 1 + random() % 30;
	g.positions.resize(vertices * 12);
	g.colours.resize(vertices * 16);
	g.indices.resize(6 * (1 + random() % 20));
	for (auto* bytes : {&g.positions, &g.colours, &g.indices}) {
		for (unsigned char& b : *bytes) {
			b = static_cast<unsigned char>(random());
		}
	}
	return g;
}

gp::Record Own(gp::Handle chip) {
	gp::Record r;
	r.chips[0] = chip;
	r.buffers[0] = chip + 1;
	r.strides[0] = 28;
	return r;
}

void EveryByte() {
	std::mt19937 random(1);
	for (int round = 0; round < 20; ++round) {
		Geometry g = Random(random, 100);
		gp::Kept kept;
		Need(!kept.Same(g.Read()));
		kept.Keep(g.Read(), g.Head());
		Need(kept.Same(g.Read()));
		for (auto* bytes : {&g.positions, &g.colours, &g.indices}) {
			for (unsigned char& b : *bytes) {
				b ^= 1;
				Need(!kept.Same(g.Read()));
				b ^= 1;
			}
		}
		gp::Sources moved = g.Read();
		moved.spans[1].address += 4;
		Need(!kept.Same(moved));
		gp::Sources shorter = g.Read();
		shorter.spans[2].size -= 1;
		Need(!kept.Same(shorter));
		gp::Sources fewer = g.Read();
		--fewer.count;
		Need(!kept.Same(fewer));
		kept.Drop();
		Need(!kept.Same(g.Read()));
	}
}

// The short question: each byte of the positions, each field of the header, each mark but the positions' - and never the
// other arrays' bytes, which is why the check has to count what it overlooks.
void InShort() {
	std::mt19937 random(6);
	Geometry g = Random(random, 100);
	gp::Kept kept;
	const auto same = [&](std::uint16_t word = 0x8001) { return kept.SameInShort(g.Head(), word, g.positions.data()); };
	Need(!same());
	kept.Keep(g.Read(), g.Head());
	Need(same() && same(0x8000));
	for (std::uint16_t bit = 1; bit < 12; ++bit) {
		Need(!same(static_cast<std::uint16_t>(0x8001 | 1u << bit)));
	}
	for (unsigned char& b : g.positions) {
		b ^= 1;
		Need(!same());
		b ^= 1;
	}
	g.colours[0] ^= 1;
	Need(same() && !kept.Same(g.Read()));
	g.colours[0] ^= 1;
	static_assert(sizeof(gp::Header) % sizeof(std::uint32_t) == 0);
	for (std::size_t i = 0; i < sizeof(gp::Header) / sizeof(std::uint32_t); ++i) {
		std::uint32_t words[sizeof(gp::Header) / sizeof(std::uint32_t)];
		gp::Header other = g.Head();
		std::memcpy(words, &other, sizeof(words));
		++words[i];
		std::memcpy(&other, words, sizeof(words));
		Need(!kept.SameInShort(other, 0x8001, g.positions.data()));
	}
	// Without its buffers, or with a record someone else wrote, the short question leaves nothing out.
	kept.record = Own(9);
	kept.changed = 5;
	Need(!gp::SkipInShort(kept, false, Own(9)) && kept.changed == 5);
	Need(gp::SkipInShort(kept, true, Own(9)) && kept.changed == 0);  // changes in a row only
	Need(!gp::SkipInShort(kept, false, Own(9)) && !gp::SkipInShort(kept, true, Own(11)));
	kept.record = gp::Record{};
	Need(!gp::SkipInShort(kept, true, gp::Record{}));
	// A declaration without its D3D object, positions no entry reads, nothing kept.
	gp::Header none = g.Head();
	none.declaration = 0;
	kept.Keep(g.Read(), none);
	Need(!kept.SameInShort(none, 0x8001, g.positions.data()));
	gp::Header elsewhere = g.Head();
	elsewhere.positions = 1;
	kept.Keep(g.Read(), elsewhere);
	Need(!kept.SameInShort(elsewhere, 0x8001, g.positions.data()));
	kept.Keep(g.Read(), g.Head());
	kept.Drop();
	Need(!same());
}

void EachShapeField() {
	std::mt19937 random(2);
	const Geometry g = Random(random, 100);
	gp::Kept kept;
	kept.Keep(g.Read(), g.Head());
	std::uint32_t gp::Shape::*const fields[] = {&gp::Shape::data,     &gp::Shape::declaration,     &gp::Shape::device,    &gp::Shape::streams, &gp::Shape::activeVertices,
	                                            &gp::Shape::vertices, &gp::Shape::activeTriangles, &gp::Shape::triangles, &gp::Shape::strips,  &gp::Shape::arrays};
	static_assert(sizeof(fields) / sizeof(fields[0]) * sizeof(std::uint32_t) == sizeof(gp::Shape));
	for (const auto field : fields) {
		gp::Sources s = g.Read();
		++(s.shape.*field);
		Need(!kept.Same(s));
	}
}

void Limits() {
	gp::Sources s;
	const unsigned char byte = 0;
	s.Add({0, &byte, 4});
	Need(!s.understood);
	s = {};
	s.Add({1, &byte, 0});
	Need(!s.understood);
	s = {};
	for (std::uint32_t i = 0; i < gp::kSpansAtMost; ++i) {
		s.Add({1, &byte, 1});
	}
	Need(s.understood);
	s.Add({1, &byte, 1});
	Need(!s.understood && s.count == gp::kSpansAtMost);
	Need(!gp::Allocated(Own(5), 0));
	Need(gp::Allocated(Own(5), 1));
	Need(!gp::Allocated(Own(5), 2));
	Need(!gp::Allocated(Own(5), gp::kStreamsAtMost + 1));
	Need(gp::IsVolatile(0x8003) && !gp::IsVolatile(0x4000) && !gp::IsVolatile(0x0FFF));
	Need(gp::MayWrite(0x4000, true) && gp::MayWrite(0x0001, false) && !gp::MayWrite(0x4000, false));
}

void Decisions() {
	std::mt19937 random(3);
	Geometry g = Random(random, 100);
	const gp::Record ring;
	const gp::Record own = Own(9);
	gp::Kept kept;
	Need(gp::Decide(kept, g.Read(), false, ring) == Verdict::First);
	kept.Keep(g.Read(), g.Head());
	for (int i = 1; i < kCreditToOwn; ++i) {
		Need(gp::Decide(kept, g.Read(), false, ring) == Verdict::Repeats);
	}
	Need(gp::Decide(kept, g.Read(), false, ring) == Verdict::MoveToOwn && !gp::BackToRing(kept, true));
	kept.record = own;
	Need(gp::Decide(kept, g.Read(), true, own) == Verdict::Skip);
	gp::Record other = own;
	other.bytes[0x4F] ^= 1;
	Need(gp::Decide(kept, g.Read(), true, other) == Verdict::RecordChanged);
	other = own;
	other.buffers[0] = 77;
	Need(gp::Decide(kept, g.Read(), true, other) == Verdict::RecordChanged);
	kept.record = gp::Record{};
	Need(gp::Decide(kept, g.Read(), true, gp::Record{}) == Verdict::RecordChanged);  // the same, but nothing allocated
	gp::Sources strange = g.Read();
	strange.understood = false;
	Need(gp::Decide(kept, strange, true, own) == Verdict::NotUnderstood && !kept.Valid());
	// Not every vertex in use: never its own buffers.
	Geometry part = Random(random, 200);
	part.positions.resize(120);
	part.colours.resize(160);
	part.active = 5;
	gp::Kept keptPart;
	keptPart.Keep(part.Read(), part.Head());
	for (int i = 0; i < 3 * kCreditToOwn; ++i) {
		Need(gp::Decide(keptPart, part.Read(), false, ring) == Verdict::Repeats);
		Need(gp::RepeatInRing(keptPart, false) == Verdict::Repeats);
	}
	// Changing at every pack: left alone for a while, then looked at again.
	kept = {};
	kept.Keep(g.Read(), g.Head());
	for (std::uint32_t i = 0; i < gp::kChangesForRest; ++i) {
		Need(!gp::Rests(kept) && kept.Valid());
		++g.positions[0];
		Need(gp::Decide(kept, g.Read(), false, ring) == Verdict::Changed);
		if (kept.Valid()) {
			kept.Keep(g.Read(), g.Head());
		}
	}
	Need(!kept.Valid());
	for (std::uint32_t i = 0; i < gp::kRest; ++i) {
		Need(gp::Rests(kept));
	}
	Need(!gp::Rests(kept));
	Need(gp::Decide(kept, g.Read(), false, ring) == Verdict::First);
}

// A geometry with buffers of its own, and its credit full.
gp::Kept Settled(const Geometry& g) {
	gp::Kept kept;
	kept.Keep(g.Read(), g.Head());
	kept.record = Own(9);
	for (int i = 0; i < kCreditToOwn; ++i) {
		Need(gp::SkipInShort(kept, true, Own(9)) && !gp::BackToRing(kept, true));
	}
	return kept;
}

// Buffers of its own are earned by packs that repeat, whichever question finds that, and lost by packs that must run.
void Credits() {
	std::mt19937 random(7);
	Geometry g = Random(random, 100);
	const gp::Record ring;
	gp::Kept kept;
	Need(gp::Decide(kept, g.Read(), false, ring) == Verdict::First && !gp::BackToRing(kept, false));
	kept.Keep(g.Read(), g.Head());
	for (int i = 1; i < kCreditToOwn; ++i) {
		kept.changed = 5;
		Need((i % 2 != 0 ? gp::RepeatInRing(kept, true) : gp::Decide(kept, g.Read(), false, ring)) == Verdict::Repeats && kept.changed == 0);
	}
	Need(gp::RepeatInRing(kept, true) == Verdict::MoveToOwn);
	// The move could not be made: it is asked again, but not at every pack.
	Need(gp::RepeatInRing(kept, true) == Verdict::Repeats);

	const auto runsOut = [](gp::Kept& of, auto&& pack) {
		int packs = 1;
		for (pack(); !gp::BackToRing(of, true) && packs < 100; ++packs) {
			pack();
		}
		return packs;
	};
	const int price = kCreditToOwn / kRepackPrice;
	Need(price * kRepackPrice == kCreditToOwn && static_cast<std::uint32_t>(price) < gp::kChangesForRest);  // it rests in the ring
	kept = Settled(g);
	Need(runsOut(kept, [&] {
		     g.declaration ^= 2;
		     Need(gp::Decide(kept, g.Read(), true, Own(9)) == Verdict::Changed);
		     kept.Keep(g.Read(), g.Head());
	     }) == price);
	Need(!gp::BackToRing(kept, false));
	kept = Settled(g);
	Need(runsOut(kept, [&] { Need(gp::Decide(kept, g.Read(), true, Own(11)) == Verdict::RecordChanged); }) == price);
	kept = Settled(g);
	gp::Sources strange = g.Read();
	strange.understood = false;
	Need(runsOut(kept, [&] { Need(gp::Decide(kept, strange, true, Own(9)) == Verdict::NotUnderstood); }) == price);
	// Its own buffers, but the store has forgotten it.
	kept = {};
	Need(gp::Decide(kept, g.Read(), true, Own(9)) == Verdict::First && gp::BackToRing(kept, true));
	// The short question alone, and the full one, pay the same.
	kept = Settled(g);
	kept.credit.Count(false);
	for (std::uint32_t i = 0; i < kRepackPrice; ++i) {
		Need(!kept.credit.Earned());
		Need(i % 2 != 0 ? gp::SkipInShort(kept, true, Own(9)) : gp::Decide(kept, g.Read(), true, Own(9)) == Verdict::Skip);
	}
	Need(kept.credit.Earned());
}

void Room() {
	std::mt19937 random(5);
	gp::Store store;
	const Geometry g = Random(random, 100);
	const auto draw = [&](gp::Handle record) {
		gp::Kept& kept = store.Of(record);
		const bool known = kept.Same(g.Read());
		if (!known) {
			store.Keep(kept, g.Read(), g.Head(), Own(record));
		}
		return known;
	};
	Need(!draw(1) && draw(1) && store.Size() == 1 && store.Bytes() >= g.positions.size() + g.colours.size() + g.indices.size());
	store.Drop(1);
	store.Drop(2);
	Need(!draw(1) && draw(1));
	// More geometries than there is room for, a few of them drawn all the time: these stay known, the old ones go.
	std::size_t most = 0;
	unsigned lost = 0;
	for (gp::Handle record = 100; record < 100 + 4 * gp::kGeometriesAtMost; ++record) {
		draw(record);
		for (gp::Handle often = 1; often <= 10; ++often) {
			lost += draw(often) ? 0 : 1;
		}
		most = store.Size() > most ? store.Size() : most;
	}
	Need(most <= gp::kGeometriesAtMost);
	Need(lost == 9);  // each once, at its first draw; the first was known
	// All in use at once and too many: it starts over, and stays within the limit.
	for (int round = 0; round < 3; ++round) {
		for (gp::Handle record = 100000; record < 100000 + 3 * gp::kGeometriesAtMost; ++record) {
			draw(record);
			Need(store.Size() <= gp::kGeometriesAtMost);
		}
	}
	// By bytes.
	Geometry big;
	big.base = 5;
	big.positions.resize(60000u * 12);
	big.colours.resize(60000u * 16);
	big.indices.resize(60000u * 6);
	const std::size_t size = big.positions.size() + big.colours.size() + big.indices.size();
	for (gp::Handle record = 1; record < 60; ++record) {
		store.Keep(store.Of(record), big.Read(), big.Head(), Own(record));
		Need(store.Bytes() < gp::kBytesAtMost + size);
	}
}

std::vector<unsigned char> PackBytes(const Geometry& g, unsigned char left) {
	const std::size_t vertices = g.positions.size() / 12;
	std::vector<unsigned char> out(vertices * 32, left);  // four bytes a vertex that nobody writes
	for (std::size_t v = 0; v < vertices; ++v) {
		std::memcpy(&out[v * 32], &g.positions[v * 12], 12);
		std::memcpy(&out[v * 32 + 12], &g.colours[v * 16], 16);
	}
	return out;
}

void CheckComparison() {
	std::mt19937 random(4);
	Geometry g = Random(random, 100);
	const auto a = PackBytes(g, 1);
	auto b = PackBytes(g, 2);
	Need(gp::SameWhereWritten(g.Read(), 0, a.data(), b.data(), a.size(), 32));
	Need(!gp::SameWhereWritten(g.Read(), 0, a.data(), b.data(), a.size() - 1, 32));
	Need(!gp::SameWhereWritten(g.Read(), 0, a.data(), b.data(), a.size(), 0));
	Need(!gp::SameWhereWritten(g.Read(), 0, a.data(), b.data(), a.size(), 24));
	for (std::size_t i = 0; i < b.size(); ++i) {
		b[i] ^= 0x40;
		Need(gp::SameWhereWritten(g.Read(), 0, a.data(), b.data(), a.size(), 32) == (i % 32 >= 28));
		b[i] ^= 0x40;
	}
}

enum class Habit { Calm, Restless, TwoLayouts, TwoLayoutsTwice, Lively, Count };

struct Model {
	Geometry g;
	gp::Kept kept;
	gp::Record record;
	bool own = false;
	std::vector<unsigned char> buffer;
	Habit habit = Habit::Calm;
	std::uint16_t word = 0x8000;
	unsigned drawn = 0;
	unsigned ownPacks = 0;
	unsigned skipped = 0;
	unsigned returned = 0;
};

// What happens to a geometry between two draws.
void Live(Model& m, std::mt19937& random) {
	const auto now = [&random](unsigned one) { return random() % one == 0; };
	if (m.habit == Habit::Restless || (m.habit == Habit::Lively && now(20)) || now(200)) {
		m.g.positions[random() % m.g.positions.size()] = static_cast<unsigned char>(random());
	}
	if (now(400)) {
		m.g.colours[random() % m.g.colours.size()] = static_cast<unsigned char>(random());
		m.word |= 0x0004;  // whoever writes another array marks it
	}
	if (now(2)) {
		m.word |= gp::kPositionsMark;
	}
	const unsigned drawsEach = m.habit == Habit::TwoLayouts ? 1 : m.habit == Habit::TwoLayoutsTwice ? 2 : 1000;
	if (m.drawn++ % drawsEach == 0) {
		m.g.declaration ^= 2;
	}
	if (now(1000)) {
		m.record.bytes[random() % gp::kRecordBytes] ^= 1;  // someone else's hand in the record
	}
}

// Many geometries, one ring: each draw decides as the plugin does and must find its own bytes in the buffer it draws from.
void Draws() {
	std::mt19937 random(20261228);
	std::vector<Model> all(2 * static_cast<std::size_t>(Habit::Count));
	for (std::size_t i = 0; i < all.size(); ++i) {
		all[i].g = Random(random, static_cast<gp::Handle>(1000 * (i + 1)));
		all[i].habit = static_cast<Habit>(i % static_cast<std::size_t>(Habit::Count));
	}
	std::vector<unsigned char> ring;
	gp::Handle chips = 50000;
	unsigned rests = 0, inShort = 0, repeats = 0;
	for (int step = 0; step < 60000; ++step) {
		Model& m = all[random() % all.size()];
		Live(m, random);
		const auto pack = [&] {
			m.ownPacks += m.own ? 1 : 0;
			(m.own ? m.buffer : ring) = PackBytes(m.g, static_cast<unsigned char>(random()));
			if (!m.own || m.record.chips[0] == 0) {
				m.record = Own(chips += 2);
			}
		};
		const bool same = m.kept.SameInShort(m.g.Head(), m.word, m.g.positions.data());
		if (gp::Rests(m.kept)) {
			++rests;
			Need(!m.own);
			pack();
		} else if (m.own && gp::SkipInShort(m.kept, same, m.record)) {
			++inShort;
			++m.skipped;
		} else {
			const gp::Sources sources = m.g.Read();
			const Verdict verdict = same && !m.own ? gp::RepeatInRing(m.kept, true) : gp::Decide(m.kept, sources, m.own, m.record);
			if (verdict == Verdict::MoveToOwn || gp::BackToRing(m.kept, m.own)) {
				m.returned += m.own ? 1 : 0;
				m.own = !m.own;
				m.record = {};
				m.buffer.clear();
			}
			repeats += verdict == Verdict::Repeats ? 1 : 0;
			if (verdict == Verdict::Skip) {
				++m.skipped;
			} else {
				pack();
			}
			if (verdict == Verdict::First || (verdict == Verdict::Changed && m.kept.Valid())) {
				m.kept.Keep(sources, m.g.Head());
			}
			if (verdict != Verdict::Skip) {
				m.kept.record = m.record;
			}
		}
		m.word = 0x8000;  // the pack, and the one left out, clear the marks
		const auto& drawn = m.own ? m.buffer : ring;
		const auto right = PackBytes(m.g, 0);
		Need(drawn.size() == right.size() && gp::SameWhereWritten(m.g.Read(), 0, drawn.data(), right.data(), right.size(), 32));
	}
	unsigned returned = 0;
	for (const Model& m : all) {
		if (m.habit == Habit::Calm) {
			Need(m.skipped * 10 > m.drawn * 9 && m.ownPacks * 40 < m.drawn);
		} else if (m.habit != Habit::Lively) {
			Need(m.ownPacks == 0 && m.skipped == 0);  // changing at every draw or every other: never out of the ring
		}
		returned += m.returned;
	}
	Need(rests > 1000);
	Need(inShort > 9000);
	Need(repeats > 1000);
	Need(returned > 0);
	std::printf("%u left out in short, %u not compared, %u repeats in the ring, %u back to it\n", inShort, rests, repeats, returned);
}

void Summary() {
	gp::Counts c;
	c.Of(Verdict::Skip) = 11;
	c.Of(Verdict::Changed) = 3;
	c.mismatches = 2;
	c.shortWrong = 4;
	c.ownPacks = 5;
	c.returned = 6;
	char line[800];
	gp::FormatSummary(c, false, line, sizeof(line));
	Need(std::string(line).find("11 packs left out") != std::string::npos && std::string(line).find("3 changed") != std::string::npos);
	Need(std::string(line).find("5 packs into buffers of their own, 6 back to the ring") != std::string::npos);
	Need(std::string(line).find("check") == std::string::npos);
	gp::FormatSummary(c, true, line, sizeof(line));
	Need(std::string(line).find("2 differ") != std::string::npos && std::string(line).find("4 wrongly") != std::string::npos);
	char little[20];
	gp::FormatSummary(c, true, little, sizeof(little));
	Need(std::string(little).size() == sizeof(little) - 1);
}

}  // namespace

int main() {
	Section("What a pack reads");
	Entries();
	Done("each selector of a declaration, missing arrays, extra data, unknown ones");
	Limits();
	Done("an empty source, too many of them, records without buffers, the data's word");
	Section("The comparison with the last pack");
	EveryByte();
	Done("each byte of each array, another address, another size, one array fewer");
	EachShapeField();
	Done("each field of the shape");
	InShort();
	Done("in short: each byte of the positions, each field, each mark, never without buffers");
	Section("The decision");
	Decisions();
	Done("every verdict, own buffers only for a geometry in full use, rest after many changes");
	Credits();
	Done("buffers of its own: earned by repeats, lost by each reason to pack, before it rests");
	Room();
	Done("the store keeps what is drawn and stays within its limits");
	Section("The check");
	CheckComparison();
	Done("every written byte is seen, the ones nobody writes are not");
	Section("Many geometries, one ring");
	Draws();
	Done("every draw finds the bytes the engine's pack makes; two layouts in turn never leave the ring");
	Summary();
	Done("the summary's line, also cut short");
	return Failures();
}
