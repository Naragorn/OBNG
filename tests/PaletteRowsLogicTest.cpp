#include "Check.h"
#include "engine/render/PaletteRowsLogic.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstring>

namespace {
namespace p = obng::engine::render::palette;
namespace su = obng::engine::scene::scene_update;
using p::Matrix;
using p::Transform;
using p::Origin;
using p::Result;
using p::Handle;

struct Port {
	Transform a{}, b{};
	mutable Matrix m{};
	Handle registers = 3;
	bool separate = true, valid = true;
	Handle Registers() const { return registers; }
	bool Separate() const { return separate; }
	bool Valid(Handle n) const { return valid && n == 1; }
	const Transform& World(Handle) const { return a; }
	const Transform& Bind(Handle) const { return b; }
	Matrix& Output(Handle) const { return m; }
};

Matrix Reference(const Transform& a, const Transform& b, const Origin& origin) {
	Transform composed;
	su::Compose(a,b,composed);
	Matrix m;
	for (unsigned r = 0; r != 3; ++r) {
		for (unsigned c = 0; c != 3; ++c) m.row[r][c] = composed.rot[3*r+c] * composed.scale;
		m.row[r][3] = composed.pos[r] - origin.xyz[r];
	}
	return m;
}

Handle state = 0x7d1b3c21;
float Value() {
	state ^= state << 13;
	state ^= state >> 17;
	state ^= state << 5;
	if ((state & 7) == 1) return std::bit_cast<float>(state & 0x80000000u);
	return static_cast<float>(static_cast<std::int32_t>(state)) * 0x1p-30f;
}

void Fill(Transform& t) {
	for (auto& f : t.rot) f = Value();
	for (auto& f : t.pos) f = Value() * 200000.f;
	t.scale = Value();
}

bool Compare() {
	Port port;
	for (int i = 0; i != 200000; ++i) {
		Fill(port.a);
		Fill(port.b);
		const Origin d{{Value()*2048,Value(),Value()*100}};
		const auto m = Reference(port.a,port.b,d);
		const auto saved = _mm_getcsr();
		if (p::Build<false>(port,1,d,0x007f) != Result::Passed ||
		    std::memcmp(&m,&port.m,sizeof(m)) || _mm_getcsr() != saved) return false;
	}
	return true;
}

void Branches() {
	constexpr unsigned normal = 0x1f80;
	constexpr std::uint16_t single = 0x007f;
	Port port;
	port.a.scale = port.b.scale = 1.f;
	port.a.rot[0] = port.a.rot[4] = port.a.rot[8] = 1.f;
	port.b = port.a;
	port.b.pos[2] = 7.f;
	const Origin origin{{1.f,2.f,3.f}};
	const auto expected = Reference(port.a,port.b,origin);
	port.m = expected;
	Check(p::Build<true>(port,1,origin,single) == Result::Passed, "compare a complete palette");
	port.m.row[2][3] = -9.f;
	Check(p::Build<true>(port,1,origin,single) == Result::Mismatch &&
	      port.m.row[2][3] == -9.f, "comparison detects and preserves the original value");
	const auto before = port.m;
	auto skipped = [&](Handle n = 1, std::uint16_t cw = 0x007f) {
		const auto old = _mm_getcsr();
		return p::Build<false>(port,n,origin,cw) == Result::Unsupported &&
		       !std::memcmp(&port.m,&before,sizeof(before)) && _mm_getcsr() == old;
	};
	Check(skipped(0) && skipped(2), "zero or invalid length");
	port.valid = false;
	Check(skipped(), "refused layout does not write");
	port.valid = true;
	port.registers = 4;
	Check(skipped(), "four registers use the original packer");
	port.registers = 3;
	port.separate = false;
	Check(skipped(), "per-bone root composition remains original");
	port.separate = true;
	Check(skipped(1,0x037f) && skipped(1,0x0c7f) && skipped(1,0x007e), "x87 precision, rounding and traps");
	for (unsigned mode : {0x8000u,0x4000u,0x2000u,0x40u,0x80u}) {
		_mm_setcsr(normal ^ mode);
		Check(skipped(), "retain the caller's MXCSR on refusal");
	}
	_mm_setcsr(normal | 0x3f);
	Check(p::Build<false>(port,1,origin,single) == Result::Passed &&
	      !std::memcmp(&port.m,&expected,sizeof(expected)) && _mm_getcsr() == (normal|0x3f),
	      "incoming sticky exceptions are preserved and do not force a refusal");
	for (float x : {std::numeric_limits<float>::infinity(),std::bit_cast<float>(0xffc15723u),
	                0x1p120f,0x1p-100f}) {
		port.a.rot[0] = port.b.rot[0] = x;
		_mm_setcsr(normal);
		Check(p::Build<false>(port,1,origin,single) == Result::Exceptional &&
		      _mm_getcsr() == normal, "invalid, nonfinite or range exception requests replay");
	}
}
}  // namespace

int main() {
	Section("Three-register skin palette rows");
	const auto initial = _mm_getcsr();
	_mm_setcsr(0x1f80);
	Check(Compare(), "200,000 transforms including zero signs match scalar composition and rebasing");
	Branches();
	_mm_setcsr(initial);
	return Failures();
}
