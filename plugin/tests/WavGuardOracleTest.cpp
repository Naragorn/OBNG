// Execute the local EXE's WAV reader, 0x006AABD0, with deterministic
// in-memory MMIO and DirectSound ports. No hardware, files or game calls
// outside the mapped reader, its cookie check and the supplied test ports.
#include "Check.h"
#include "ExeImage.h"
#include "WavGuardBridge.h"

#include <array>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {
namespace w = obng::plugin::wav_bridge;
namespace g = w::guard;
namespace image = obng::tests::exe_image;
using H = w::Handle;
using Result = w::Plan::Result;
static_assert(sizeof(void*) == sizeof(H));

template<class T>
H Addr(T p) { return reinterpret_cast<H>(p); }

enum class Fault { None, Create, Lock, Advance };
struct IO {
	g::Pcm pcm{1,1,8000,16000,2,16};
	int readBytes = 16, alloc = 0, freed = 0, close = 0, fills = 0;
	int creates = 0, locks = 0, unlocks = 0, released = 0;
	Fault fault = Fault::None;
	std::array<UInt8,64> source{}, output{};
	UInt8 formats[2][18]{};
	H buffer = 0;
	H desc[9]{};
} io;

H fs[2]{}, sound[4]{}, buffer[20]{};
H filesystem = Addr(fs), device = Addr(sound), sample = Addr(buffer);
H manager[44]{};

H __thiscall Exists(void*, const char*, H, H, H) { return 1; }
H __stdcall Open(const char*, H, H) { return 1; }
H __stdcall Close(H, H) { ++io.close; return 0; }
H __stdcall Ascend(H, H, H) { return 0; }
H __stdcall Descend(H, H* chunk, H, H) {
	chunk[1] = chunk[0] == 0x61746164u ? io.source.size() : sizeof(io.pcm);
	return 0;
}
std::int32_t __stdcall Read(H, H dest, std::int32_t size) {
	if (size != 16) std::abort();
	if (io.readBytes > 0) std::memcpy(w::Pointer(dest), &io.pcm, io.readBytes);
	return io.readBytes;
}
H __stdcall Info(H, H* info, H) {
	info[7] = Addr(io.source.data());
	info[8] = info[7] + (io.fault == Fault::Advance ? 0 : io.source.size());
	return 0;
}
H __stdcall Advance(H, H, H) { ++io.fills; return 1; }

void* __cdecl Allocate(H bytes) {
	if (io.alloc == 2 || bytes != 18) std::abort();
	return io.formats[io.alloc++];
}
void __cdecl Free(void* p) {
	if (p != io.formats[0]) std::abort();
	++io.freed;
}

int __stdcall Create(H, H*, H* slot, H) {
	++io.creates;
	if (io.fault == Fault::Create) return -1;
	*slot = Addr(&sample);
	return 0;
}
int __stdcall Lock(H, H, H size, H* data, H* count, H, H, H) {
	++io.locks;
	if (io.fault == Fault::Lock) return -1;
	if (size != io.output.size()) std::abort();
	*data = Addr(io.output.data());
	*count = size;
	return 0;
}
int __stdcall Unlock(H, H, H, H, H) { ++io.unlocks; return 0; }

struct Port {
	H Load(H slot) { return *static_cast<H*>(w::Pointer(slot)); }
	void Clear(H slot) { *static_cast<H*>(w::Pointer(slot)) = 0; }
	void Release(H value) {
		if (io.buffer || value != Addr(&sample)) std::abort();
		++io.released;
	}
};
void __fastcall Drop(H slot, H value) {
	Port port;
	if (!g::Discard(port, slot, value)) std::abort();
}
std::int32_t __stdcall GuardedRead(H f, H dest, std::int32_t count) {
	const auto read = *static_cast<const w::Read*>(w::Pointer(w::kReadSlot));
	const auto got = read(f, dest, count);
	w::InspectRead(got, dest);
	return got;
}

bool Write(H where, const void* p, H bytes) {
	std::memcpy(w::Pointer(where), p, bytes);
	return true;
}

void Redirect(H base, H dest) {
	UInt8 bytes[5];
	obng::plugin::CodeWriter code(bytes, sizeof(bytes), base);
	code.JumpRelative(dest);
	Write(base, bytes, sizeof(bytes));
}

bool Ports() {
	if (mprotect(w::Pointer(image::kTextStart), image::kTextSize, PROT_READ | PROT_WRITE) ||
	    mprotect(w::Pointer(image::kRdataStart), image::kRdataSize, PROT_READ | PROT_WRITE)) return false;
	// These are test-only services of the mapped image. The WINMM
	// addresses are the corresponding Steam build's import slots.
	fs[1] = Addr(&Exists);
	sound[3] = Addr(&Create);
	buffer[11] = Addr(&Lock);
	buffer[19] = Addr(&Unlock);
	manager[2] = Addr(&device);
	*static_cast<H*>(w::Pointer(0x00B33A04)) = Addr(&filesystem);
	const H mmio[]{Addr(&Ascend),Addr(&Close),Addr(&Advance),Addr(&Descend),Addr(&Open),Addr(&Read),Addr(&Info)};
	Write(0x00A282C8, mmio, sizeof(mmio));
	Redirect(0x00401F00, Addr(&Allocate));
	Redirect(0x00401F20, Addr(&Free));
	Redirect(0x00981630, Addr(&std::memset));
	return mprotect(w::Pointer(image::kRdataStart), image::kRdataSize, PROT_READ) == 0 &&
	       mprotect(w::Pointer(image::kTextStart), image::kTextSize, PROT_READ | PROT_EXEC) == 0;
}

unsigned Run(Fault fault = Fault::None, int count = 16, unsigned bits = 16, H rate = 8000, unsigned tag = 1) {
	io = IO{};
	io.readBytes = count;
	io.pcm.bits = bits;
	io.pcm.rate = rate;
	io.pcm.tag = tag;
	io.fault = fault;
	for (unsigned i = 0; i != io.source.size(); ++i) io.source[i] = i+1;
	using Reader = UInt16(__thiscall*)(void*, H*, const char*, H, H*);
	const auto reader = reinterpret_cast<Reader>(0x006AABD0);
	return reader(manager, &io.buffer, "unit.wav", 1, io.desc);
}

bool Success() {
	return io.buffer == Addr(&sample) && io.desc[2] == io.source.size() &&
	       io.desc[4] == Addr(io.formats[1]) && !std::memcmp(io.formats[1], &io.pcm, 16) &&
	       io.output == io.source && io.alloc == 2 && io.freed == 1 && io.close == 1 &&
	       io.creates == 1 && io.locks == 1 && io.unlocks == 1 && !io.released;
}

void Before() {
	Check(Run() == 4 && Success(), "original copies a complete PCM buffer and returns its duration");
	Check(!Run(Fault::Create) && io.freed == 1 && !io.buffer && io.close == 1, "original failed creation frees the format");
	Check(!Run(Fault::Lock) && io.alloc == 1 && !io.freed && io.buffer && !io.unlocks && io.close == 1,
	      "original lock failure leaves the format and the returned buffer");
	Check(!Run(Fault::Advance) && io.freed == 1 && io.buffer && io.unlocks == 1 && io.close == 1,
	      "original refill failure unlocks but leaves the returned buffer");
}

void After() {
	Check(Run() == 4 && Success(), "unchanged successful data, return and ownership");
	Check(!Run(Fault::Create) && io.freed == 1 && !io.buffer && !io.released && io.close == 1, "no buffer when creation fails");
	Check(!Run(Fault::Lock) && !io.buffer && io.released == 1 && io.freed == 1 && !io.unlocks && io.close == 1,
	      "lock failure releases both, no spurious unlock");
	Check(!Run(Fault::Advance) && io.fills == 1 && !io.buffer && io.released == 1 && io.freed == 1 &&
	      io.unlocks == 1 && io.close == 1, "refill failure unlocks and releases both once");
	Check(!Run(Fault::None,16,16,8000,3) && !io.creates && io.close == 1, "unchanged rejection of non-PCM");
	bool closed = true;
	for (int n = -1; n < 16; ++n) {
		closed &= !Run(Fault::None,n) && !io.alloc && !io.creates && io.close == 1;
	}
	Check(closed, "short or failed reads take the old non-PCM close path");
	Check(!Run(Fault::None,16,7) && !io.alloc && io.close == 1, "reject zero bytes per sample");
	Check(!Run(Fault::None,16,8,999) && !io.alloc && io.close == 1, "reject zero samples per millisecond");
	Check(Run(Fault::None,16,8,1000) == 64 && io.creates == 1 && io.close == 1, "accept the lowest safe divisors");
}

bool TryWrites(const w::Plan& plan) {
	for (int fail = 1; fail <= 3; ++fail) {
		int call = 0;
		const auto outcome = plan.Apply([&](H address, const void* p, H n) {
			return ++call != fail && Write(address,p,n);
		});
		if (outcome != Result::WriteFailed || !w::OriginalBody()) return false;
	}
	int attempts = 0;
	const auto failed = plan.Apply([&](H, const void*, H) { return ++attempts == 1; });
	Check(failed == Result::RollbackFailed && attempts == 3, "surface a rollback failure");
	for (H address : {0x006AABD6u, 0x006AAC05u, 0x006AAC4Eu, w::kFormat + 12u, w::kClose, w::kFailedFill}) {
		auto* inner = static_cast<UInt8*>(w::Pointer(address));
		*inner ^= 1;
		const auto refused = plan.Apply(&Write);
		*inner ^= 1;
		if (refused != Result::Refused || !w::OriginalBody()) return false;
	}
	return true;
}

bool Install() {
	constexpr auto size = w::kStub * 2;
	auto* p = static_cast<UInt8*>(mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
	if (p == MAP_FAILED) return false;
	Check(!w::Emit(p, w::kStub-1, Addr(p), Addr(&Drop), w::kFree), "reject a short stub buffer");
	if (!w::Emit(p, w::kStub, Addr(p), Addr(&Drop), w::kFree) ||
	    !w::Emit(p+w::kStub, w::kStub, Addr(p+w::kStub), Addr(&Drop), w::kClose) ||
	    mprotect(p, size, PROT_READ | PROT_EXEC)) return false;
	const w::Plan plan(Addr(&GuardedRead), Addr(p));
	if (mprotect(w::Pointer(image::kTextStart), image::kTextSize, PROT_READ | PROT_WRITE)) return false;
	Check(TryWrites(plan), "rollback on each failed write and refuse another patch");
	if (plan.Apply(&Write) != Result::Installed) return false;
	Check(plan.Apply(&Write) == Result::Refused, "never install twice");
	return mprotect(w::Pointer(image::kTextStart), image::kTextSize, PROT_READ | PROT_EXEC) == 0;
}
}  // namespace

int main() {
	std::string where;
	if (!image::Map(&where)) {
		std::printf("SKIPPED: expected Steam 1.2.0416 reference at %s\n", where.c_str());
		return 77;
	}
	Section("WAV reader 0x006AABD0 with simulated devices");
	if (!w::OriginalBody() || !Ports()) {
		std::fputs("Could not verify or prepare the mapped WAV reader\n", stderr);
		return 1;
	}
	Before();
	if (!Install()) {
		std::fputs("Could not install the guards\n", stderr);
		return 1;
	}
	After();
	return Failures();
}
