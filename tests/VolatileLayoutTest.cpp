#include "Check.h"
#include "engine/render/VolatileLayout.h"

using namespace obng::engine::render::volatile_pack;

namespace {

Layout Layout88() {
	Layout l{};
	l.stride = 88;
	l.count = 8;
	l.entries[0] = {0, 0, 0, 2, 0, 0, 0};
	l.entries[1] = {0, 12, 1, 2, 0, 1, 0};
	l.entries[2] = {0, 24, 2, 4, 0, 2, 0};
	l.entries[3] = {0, 28, 3, 2, 0, 3, 0};
	l.entries[4] = {0, 40, 4, 3, 0, 10, 0};
	l.entries[5] = {0, 56, 5, 1, 0, 5, 0};
	l.entries[6] = {0, 64, 0x80000000u, 2, 0, 6, 0};
	l.entries[7] = {0, 76, 0x80000001u, 2, 0, 7, 0};
	return l;
}

void TestLayout() {
	Section("Independent snapshots of stream declarations");
	const Layout a = Layout88();
	auto b = a;
	Check(a.Matches(b), "matching fields in different objects");
	b.stride = 72;
	Check(!a.Matches(b) && !b.Matches(a), "Vilverin 88 to 72 and 72 to 88 must repack");
	b = a;
	b.software = 1;
	Check(!a.Matches(b), "software processing flag");
	b = a;
	b.count = 1;
	Check(!a.Matches(b), "entry count");
	b = a;
	b.entries[1].offset = 16;
	Check(!a.Matches(b), "equal stride with a moved entry");
	b = a;
	b.entries[1].selector = 3;
	Check(!a.Matches(b), "same size, different input");
	b = a;
	b.entries[1].type = 4;
	Check(!a.Matches(b), "same size, different conversion");
	b = a;
	b.entries[1].usage = 5;
	Check(!a.Matches(b), "different usage");
	b = a;
	b.entries[1].index = 5;
	Check(!a.Matches(b), "different usage index");
	b = a;
	b.count = kLayoutLimit + 1;
	Check(!b.Matches(b), "refuse oversized descriptor before comparison");
	b = a;
	b.stride = 0;
	Check(!b.Matches(b) && !Layout{}.Matches({}), "no empty snapshots");
}

void TestReuse() {
	Section("A different declaration can only reuse a proven equivalent stream");
	Inputs in{kVolatile, false, true, true, true, true, true, 2, 1};
	const auto a = Layout88();
	auto allow = [&] { return EquivalentPack(in, a); };
	Check(Decide(in) == Verdict::DeclarationChanged && allow(), "ordinary route still refuses the changed handle");
	for (auto field : {&Inputs::allocated, &Inputs::sourceReadable, &Inputs::haveKept, &Inputs::sourceSame, &Inputs::buffersOwned}) {
		in.*field = false;
		Check(!allow(), "a prerequisite is missing");
		in.*field = true;
	}
	in.force = true;
	Check(!allow(), "force");
	in.force = false;
	in.consistencyWord = kStatic;
	Check(!allow(), "wrong consistency");
	in.consistencyWord = kVolatile;
	in.declaration = 0;
	Check(!allow(), "unknown incoming layout");
	in.declaration = 2;
	in.packedDeclaration = 0;
	Check(!allow(), "failed previous pack");
	in.packedDeclaration = 2;
	Check(!allow(), "same handle goes through the original decision");
	in.packedDeclaration = 1;
	auto b = a;
	b.stride = 72;
	Check(!EquivalentPack(in, b), "unverified 72-byte layouts still use the original");
	b = a;
	b.entries[7].selector = 14;
	Check(!EquivalentPack(in, b), "unverified equal-stride layouts also use the original");
}

void TestBinding() {
	Section("The identities and metadata attached to a live record must survive");
	Binding a{};
	a.chip = 5;
	a.buffer = 6;
	a.partition = 7;
	a.skin = 8;
	a.owner = 9;
	a.vertices = 10;
	a.stride = 88;
	a.indexBuffer = 11;
	a.device = 12;
	Check(a.Matches(a), "one valid binding");
	Check(!Binding{}.Matches({}), "no record");
	for (auto field : {&Binding::chip, &Binding::buffer, &Binding::owner, &Binding::skin, &Binding::partition, &Binding::vertices,
	                   &Binding::stride, &Binding::indexBuffer, &Binding::device, &Binding::textures, &Binding::extra, &Binding::weights,
	                   &Binding::map, &Binding::indices, &Binding::bones, &Binding::triangles, &Binding::colours}) {
		auto b = a;
		++(b.*field);
		Check(!a.Matches(b), "metadata or input change invalidates the kept layout");
	}
}

}  // namespace

int main() {
	TestLayout();
	TestReuse();
	TestBinding();
	return Failures();
}
