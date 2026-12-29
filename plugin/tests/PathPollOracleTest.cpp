// Compare one shifted 0x00683420 turn with the EXE's normal turn.
// The poll, semaphore acquisition and deferred request are real. Replace
// the OS, high actors, lock and queue endpoints with deterministic ports.
#include "Check.h"
#include "ExeImage.h"
#include "PathBuilderPort.h"

#include <array>
#include <cstring>
#include <string>

namespace {
namespace pb = obng::plugin::path_builder;
namespace pp = obng::engine::path_poll;
namespace image = obng::tests::exe_image;
using H = pp::Handle;
static_assert(sizeof(void*) == sizeof(H));

struct Sample {
	pb::Layout builder;
	pb::Worker thread;
	H pad, token;
	H count, trace[16], cancelled, depth, delta, sleeping, expectedPath, highCalls, completed;
};
static_assert(offsetof(Sample, token) == offsetof(Sample, thread) + 0x34);
Sample state{};
std::array<H, 3> table;
bool valid = true;
constexpr H kSleep = 0x00B350E8;
constexpr H kLock = 0x00B3C000;

template <class P>
H Addr(P p) { return reinterpret_cast<H>(p); }

H& Word(H address) { return *reinterpret_cast<H*>(address); }

void Trace(H event) {
	if (state.count >= 16) valid = false;
	else state.trace[state.count++] = event;
}

void __fastcall Enter(H self, H) {
	valid &= self == kLock && state.depth == 0;
	++state.depth;
	Trace(2);
}

void __fastcall Leave(H self, H) {
	valid &= self == kLock && state.depth == 1;
	--state.depth;
	Trace(9);
}

void __fastcall High(H self, H, H delta, H sleep) {
	valid &= self == 0x1234 && !state.depth;
	state.delta = delta;
	state.sleeping = sleep;
	++state.highCalls;
	Trace(1);
	if (state.cancelled == 1) state.builder.current = 0;
	if (state.cancelled == 2) Word(pb::kManager) = 0;
	if (state.cancelled == 3) ++state.builder.high;
}

H __stdcall Take(H semaphore, H timeout) {
	valid &= state.depth == 1 && semaphore == state.token && timeout == UINT32_MAX && state.thread.completed == 1;
	Trace(3);
	return 0;
}

long __stdcall Drop(std::int32_t* count) {
	valid &= count == &state.thread.completed && state.depth == 1;
	Trace(4);
	return --*count;
}

void __fastcall Cleanup(H self, H) {
	valid &= self == Addr(&state.builder) && state.depth == 1;
	Trace(5);
}

void __fastcall Complete(H self, H, H path) {
	valid &= self == Addr(&state.builder) && path == state.expectedPath && state.depth == 1;
	valid &= !state.builder.current && !state.builder.status && state.builder.regular > 1;
	--state.builder.regular;
	++state.completed;
	Trace(6);
}

void __fastcall Next(H self, H) {
	valid &= self == Addr(&state.builder) && state.depth == 1 && state.completed == 1;
	state.builder.current = state.expectedPath + 4;
	state.builder.status = 1;
	Trace(7);
}

void Redirect(H address, H target) {
	auto* const bytes = reinterpret_cast<std::uint8_t*>(address);
	const H relative = target - (address + 5);
	bytes[0] = 0xe9;
	std::memcpy(bytes + 1, &relative, 4);
}

bool Ports() {
	auto* const text = reinterpret_cast<void*>(image::kTextStart);
	auto* const data = reinterpret_cast<void*>(image::kRdataStart);
	if (mprotect(text, image::kTextSize, PROT_READ | PROT_WRITE) ||
	    mprotect(data, image::kRdataSize, PROT_READ | PROT_WRITE)) return false;
	Redirect(0x0049F470, Addr(&Enter));
	Redirect(0x0049F480, Addr(&Leave));
	Redirect(pb::kHigh, Addr(&High));
	Redirect(0x00682950, Addr(&Complete));
	Redirect(0x006829C0, Addr(&Next));
	Word(0x00A280CC) = Addr(&Take);
	Word(0x00A2807C) = Addr(&Drop);
	table[2] = Addr(&Cleanup);
	return mprotect(text, image::kTextSize, PROT_READ | PROT_EXEC) == 0 &&
	       mprotect(data, image::kRdataSize, PROT_READ) == 0;
}

bool Signatures() {
	if (!pb::Compatible(image::BytesAre)) return false;
	unsigned sites = 0;
	pb::Compatible([&](H, const std::uint8_t*, H) { ++sites; return true; });
	for (unsigned bad = 1; bad <= sites; ++bad) {
		unsigned calls = 0;
		const auto read = [&](H, const std::uint8_t*, H) { return ++calls != bad; };
		if (pb::Compatible(read) || calls != bad) return false;
	}
	return sites == 10;
}

void Prepare(H i, H outcome) {
	state = {};
	state.expectedPath = 0x10000 + 4 * i;
	state.token = 200 + i;
	auto& b = state.builder;
	b.pad[0] = Addr(table.data());
	b.status = 1;
	b.worker = Addr(&state.thread);
	b.current = state.expectedPath;
	b.regular = 2 + i % 482;
	state.thread.completed = 1;
	Word(pb::kManager) = Addr(&b);
	Word(kSleep) = i % 21;
	if (outcome <= 3) state.cancelled = outcome;
	if (outcome == 4) b.regular = 1;
	if (outcome == 5) b.status = 2;
	if (outcome == 6) state.thread.completed = 0;
	if (outcome == 7) state.thread.completed = -1;
	if (outcome == 8) b.worker = 0;
	if (outcome == 9) Word(pb::kManager) = 0;
}

bool Pair(H i, H outcome) {
	const H delta = i * 0x7381267u;
	const H sleep = outcome == 10;
	const bool advance = outcome != 11;
	const bool poll = outcome == 0;
	pb::Port port;
	Prepare(i, outcome);
	port.High(0x1234, delta, sleep);
	if (poll) port.Update(Addr(&state.builder));
	const auto original = state;
	const H manager = Word(pb::kManager), pending = Word(kSleep);
	Prepare(i, outcome);
	const auto observed = pp::HighThenPoll(port, 0x1234, delta, sleep, advance);
	const auto wanted = poll ? pp::Result::Advanced : advance ? pp::Result::Skipped : pp::Result::Ready;
	return valid && state.highCalls == 1 && state.delta == delta && state.sleeping == sleep && !state.depth &&
	       !std::memcmp(&state, &original, sizeof(state)) && manager == Word(pb::kManager) &&
	       state.completed == H(poll) && pending == Word(kSleep) && pending == i % 21 + H(poll) && wanted == observed;
}
}  // namespace

int main() {
	std::string file;
	if (!image::Map(&file)) {
		std::puts("SKIP PathPollOracleTest requires the 1.2.416 executable");
		return 77;
	}
	if (!Signatures() || !Ports()) {
		std::puts("FAIL path poll sites or ports");
		return 1;
	}
	for (H i = 0; i < 512; ++i) {
		for (H outcome = 0; outcome < 12; ++outcome) {
			if (!Pair(i, outcome)) {
				std::printf("FAIL path poll pair %u outcome %u\n", i, outcome);
				return 1;
			}
		}
	}
	std::puts("PathPollOracleTest: PASS, 512 full turns and 5632 guarded controls");
	return 0;
}
