// Run the entire native 0x007655F0 before and after each bridge. Supply
// preallocated skin storage, synthetic nodes and the final renderer virtual.
#include "Check.h"
#include "ExeImage.h"
#include "PaletteRowsBridge.h"

#include <array>
#include <bit>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {
namespace pb = obng::plugin::palette_bridge;
namespace p = obng::engine::render::palette;
namespace e = pb::port;
namespace image = obng::tests::exe_image;
using H = p::Handle;
using T = p::Transform;
static_assert(sizeof(void*) == sizeof(H));

template<class P>
H Addr(P ptr) { return reinterpret_cast<H>(ptr); }

constexpr H kN = 132;
struct Node { H before[25]; T world; };
struct Bind { T local; H extra[6]; };
struct SkinData { H prefix[3]; T toRoot; H n, records; };
static_assert(offsetof(Node,world) == 0x64 && sizeof(Bind) == 0x4C);
static_assert(offsetof(SkinData,n) == 0x40 && offsetof(SkinData,records) == 0x44);

struct Output {
	std::array<H,16*kN+2> matrix;
	std::array<H,16> scratch;
	H stamp, calls, normalized;
	bool operator==(const Output&) const = default;
};
Output out;
Node node[kN], root;
Bind bind[kN];
H nodes[kN], skin[11], renderer[0x8b4/4], manager[16], table[64], device;
SkinData data;
T world;
H regs, separate;
H passed, bones, unsupported, exceptional, mismatches;

void __thiscall Normalize(H* self, H value) {
	if (self != &device) std::abort();
	++out.calls;
	out.normalized = value & 0xFF;
}

void Record(p::Result result, H count) {
	using enum p::Result;
	switch (result) {
		case Passed: ++passed; bones += count; break;
		case Unsupported: ++unsupported; break;
		case Exceptional: ++exceptional; break;
		case Mismatch: ++mismatches; break;
	}
}

void __fastcall Compare(const e::Frame* f) {
	Record(e::Run<true>(*f),f->count);
}
bool __fastcall Route(const e::Frame* f) {
	const auto result = e::Run<false>(*f);
	Record(result,f->count);
	return result == p::Result::Passed;
}

void SetCW(std::uint16_t word) { asm volatile("fldcw %0" : : "m"(word)); }
H rng;
float Value() {
	rng ^= rng << 13;
	rng ^= rng >> 17;
	rng ^= rng << 5;
	if ((rng & 7) == 0) return std::bit_cast<float>(rng & 0x80000000u);
	return static_cast<float>(static_cast<std::int32_t>(rng)) * 0x1p-30f;
}
T Transform() {
	T t;
	for (auto& f : t.rot) f = Value();
	for (auto& f : t.pos) f = Value() * 200000.f;
	t.scale = Value();
	return t;
}

void Prepare(H index, H n) {
	rng = index + 347;
	out.matrix.fill(0xfacecf37);
	out.scratch.fill(0xabcda177);
	out.stamp = out.calls = out.normalized = 0;
	world = Transform();
	root.world = Transform();
	root.world.scale = 1.f;
	data.toRoot = Transform();
	data.n = n;
	data.records = Addr(bind);
	for (H i = 0; i != n; ++i) {
		node[i].world = Transform();
		bind[i].local = Transform();
		nodes[i] = Addr(node+i);
	}
	const p::Origin origin{{Value()*32768,Value()*32768,Value()}};
	std::memcpy(e::su::Pointer(e::kOrigin),&origin,sizeof(origin));
	regs = 3;
	separate = 1;
	skin[2] = Addr(&data);
	skin[4] = Addr(&root);
	skin[5] = Addr(nodes);
	skin[6] = 0;
	skin[7] = kN;
	skin[8] = Addr(out.matrix.data()+1);
	skin[9] = regs;
	skin[10] = Addr(out.scratch.data());
	manager[15] = index + 1;
	renderer[0x8b0/4] = Addr(manager);
	renderer[0x8ac/4] = Addr(&device);
	device = Addr(table);
	table[63] = Addr(&Normalize);
}

void Invoke() {
	using F = void (__thiscall *)(H*, H*, const T*, H, H, H);
	reinterpret_cast<F>(e::kMethod)(renderer,skin,&world,0,regs,separate);
	out.stamp = skin[6];
}

constexpr H kCases = 1800;
void Trial(H i) {
	Prepare(i,1+i%kN);
	switch (i) {
		case 0: data.n = 0; break;
		case 1: regs = skin[9] = 4; break;
		case 2: separate = 0; break;
		case 3: skin[6] = manager[15]; break;
		case 4: SetCW(0xc7f); break;
		case 5: SetCW(0x37f); break;
		case 6: node[0].world.rot[0] = bind[0].local.rot[0] = 0x1p120f; break;
		case 7: node[0].world.rot[0] = bind[0].local.rot[0] = 0x1p-100f; break;
		case 8: node[0].world.rot[0] = std::bit_cast<float>(0x7fc01594u); break;
		case 9: _mm_setcsr(0x9f80); break;
		default: break;
	}
	Invoke();
	SetCW(0x007f);
	_mm_setcsr(0x1f80);
}

bool Write(H at, const void* src, H n) {
	std::memcpy(e::su::Pointer(at),src,n);
	return true;
}

bool Protect(int flags) {
	return !mprotect(e::su::Pointer(image::kTextStart),image::kTextSize,flags);
}

bool Edits(const pb::Plan& plan, H base) {
	Check(!plan.Apply(base,[](H,const void*,H) { return false; }) && e::Original(), "write failure reported");
	for (H at : {e::kMethod,e::kLoop,e::kFinish,0x0053D7C0u,0x00710100u,0x0071020Eu}) {
		auto* byte = static_cast<UInt8*>(e::su::Pointer(at));
		*byte ^= 1;
		const bool refused = !plan.Apply(base,&Write);
		*byte ^= 1;
		if (!refused || !e::Original()) return false;
	}
	return plan.Apply(base,&Write) && !plan.Apply(base,&Write);
}

void TestLayout() {
	Prepare(0,5);
	e::Port port{Addr(nodes),Addr(bind),skin[8]};
	Check(port.Valid(5) && !port.Valid(0) && !port.Valid(UINT32_MAX), "valid span and count limits");
	Check(!e::Span(0,4) && !e::Span(3,4) && !e::Span(0xfffffffc,8), "null, unaligned and wrapped");
	const auto valid = port;
	for (H addr : {Addr(node+4),Addr(nodes),Addr(bind),e::kOrigin}) {
		port.output = addr;
		Check(!port.Valid(5), "decline overlap with a later input or the shared origin");
	}
	nodes[4] = 0;
	Check(!valid.Valid(5), "invalid last node before the first write");
	e::Frame f{};
	f.count = 5; f.nodes = Addr(nodes); f.skin = Addr(skin); f.registers = 3; f.separate = 1;
	auto rejects = [&] { return e::Run<false>(f) == p::Result::Unsupported; };
	Prepare(0,5);
	Check(rejects(), "require the destination and data at loop entry");
	f.locals[4] = skin[8]; f.locals[5] = skin[2];
	skin[7] = 4;
	Check(rejects(), "short capacity");
	skin[7] = kN;
	skin[9] = 4;
	Check(rejects(), "changed register count");
	skin[9] = 3;
	++f.count;
	Check(rejects(), "changed bone count");
	--f.count;
	++f.nodes;
	Check(rejects(), "changed node list");
}

void Benchmark(const char* label) {
	if (!std::getenv("OBNG_PALETTE_BENCH")) return;
	using clock = std::chrono::steady_clock;
	for (H n : {8u,40u,128u}) {
		Prepare(277,n);
		constexpr H repeats = 30000;
		double sum = 0, worst = 0;
		for (int block = 0; block != 20; ++block) {
			const auto start = clock::now();
			for (H i = 0; i != repeats/20; ++i) {
				++manager[15];
				Invoke();
			}
			const double ns = std::chrono::duration<double,std::nano>(clock::now()-start).count() / (repeats/20);
			sum += ns;
			if (ns > worst) worst = ns;
		}
		std::printf("%s %u bones, %.1f ns per call, %.1f worst block mean\n",label,n,sum/20,worst);
	}
}

bool Exercise(bool shadow, const std::vector<Output>& expected) {
	const pb::Plan plan{shadow};
	auto* p = static_cast<UInt8*>(mmap(nullptr,plan.kStub,PROT_READ | PROT_WRITE,
	                                  MAP_PRIVATE | MAP_ANONYMOUS,-1,0));
	if (p == MAP_FAILED) return false;
	const auto hook = shadow ? Addr(&Compare) : Addr(&Route);
	Check(!plan.Emit(p,3,Addr(p),hook), "a truncated stub is rejected");
	if (!plan.Emit(p,plan.kStub,Addr(p),hook) || mprotect(p,plan.kStub,PROT_READ | PROT_EXEC)) return false;
	UInt8 saved[10];
	std::memcpy(saved,e::su::Pointer(plan.Site()),plan.Length());
	if (!Protect(PROT_READ | PROT_WRITE) || !Edits(plan,Addr(p)) || !Protect(PROT_READ | PROT_EXEC)) return false;
	passed = bones = unsupported = exceptional = mismatches = 0;
	for (H i = 0; i != kCases; ++i) {
		Trial(i);
		if (expected[i] != out) {
			std::printf("different output at %u, %s\n",i,shadow ? "compare" : "route");
			return false;
		}
	}
	std::printf("%s %u palettes / %u bones, %u unsupported, %u replay, %u mismatches\n",
	            shadow ? "compare" : "route", passed,bones,unsupported,exceptional,mismatches);
	Check(passed == kCases-10 && !mismatches && exceptional == 3 && unsupported == (shadow ? 6u : 5u),
	      "all eligible palettes reached the kernel and every refusal matched");
	if (!shadow) Benchmark("route");
	if (!Protect(PROT_READ | PROT_WRITE)) return false;
	Write(plan.Site(),saved,plan.Length());
	return Protect(PROT_READ | PROT_EXEC) && e::Original() && !munmap(p,plan.kStub);
}
}  // namespace

int main() {
	std::string where;
	if (!image::Map(&where)) {
		std::printf("SKIPPED: expected Steam 1.2.0416 reference at %s\n", where.c_str());
		return 77;
	}
	Section("Preallocated 0x007655F0 skin palettes");
	if (!e::Original()) return 1;
	SetCW(0x007f);
	_mm_setcsr(0x1f80);
	TestLayout();
	std::vector<Output> expected;
	expected.reserve(kCases);
	for (H i = 0; i != kCases; ++i) {
		Trial(i);
		if (out.calls != (i == 3 ? 0u : 1u) || out.stamp != manager[15] ||
		    out.matrix.front() != 0xfacecf37 || out.matrix.back() != 0xfacecf37) return 1;
		expected.push_back(out);
	}
	Benchmark("original");
	Check(Exercise(true,expected), "shadow leaves all bytes, stamp and state calls unchanged");
	Check(Exercise(false,expected), "route and original agree on all bytes, stamp and state calls");
	return Failures();
}
