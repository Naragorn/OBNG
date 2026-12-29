#include "Check.h"
#include "engine/sound/WavGuardLogic.h"

#include <array>
#include <limits>

namespace {
namespace g = obng::engine::sound::wav_guard;
using D = g::Decision;

void Headers() {
	g::Pcm p{1,2,44100,176400,4,16};
	Check(g::Inspect(16,p) == D::Pass, "ordinary stereo");
	bool complete = true;
	for (int n = -1; n <= 17; ++n) {
		if (n != 16) complete &= g::Inspect(n,p) == D::Incomplete;
	}
	Check(complete, "only a complete header can supply the divisors");
	p = {3,0,0,0,0,0};
	Check(g::Inspect(16,p) == D::Unsupported && !g::Reject(D::Unsupported), "let the engine reject other codecs");
	p.tag = 1;
	Check(g::Inspect(16,p) == D::ZeroWidth, "width checked before rate");
	p.bits = 8;
	Check(g::Inspect(16,p) == D::ZeroRate, "zero frequency");
	p.rate = 1000;
	Check(g::Inspect(16,p) == D::Pass, "do not replace device format validation");
	bool agree = true;
	for (std::uint32_t width = 0; width < 65536; ++width) {
		p.bits = static_cast<std::uint16_t>(width);
		for (auto rate : {0u, 999u, 1000u, 22050u, 96000u, std::numeric_limits<std::uint32_t>::max()}) {
			p.rate = rate;
			const bool unsafe = (p.bits >> 3) == 0 || p.rate / 1000 == 0;
			agree &= g::Reject(g::Inspect(16,p)) == unsafe;
		}
	}
	Check(agree, "all bit depths and both rate boundaries match the two integer divisors");
}

struct Fake {
	std::uint32_t live = 99, last = 0, calls = 0;
	bool clear = false;
	std::uint32_t Load(std::uint32_t slot) { return slot == 12 ? live : 0; }
	void Clear(std::uint32_t slot) { if (slot == 12) live = 0; }
	void Release(std::uint32_t value) {
		clear = !live;
		last = value;
		++calls;
	}
};

void Cleanup() {
	Fake port;
	Check(!g::Discard(port, 0, 99) && !g::Discard(port, 12, 0), "skip missing slot and buffer");
	Check(!g::Discard(port, 12, 33) && !port.calls && port.live == 99, "leave a replaced slot alone");
	Check(g::Discard(port, 12, 99) && port.clear && port.last == 99, "clear before releasing the failed buffer");
	Check(!g::Discard(port, 12, 99) && port.calls == 1, "no double release");
}
}  // namespace

int main() {
	Section("WAV header and failed buffer ownership");
	Headers();
	Cleanup();
	return Failures();
}
