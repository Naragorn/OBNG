// Exercise the real frame call and the plugin's entry jump. Only the pump
// body is a deterministic observer. No files or other processes are patched.
#include "CellFramePump.h"
#include "Check.h"
#include "EntryDetour.h"
#include "ExeImage.h"
#include "engine/world/CellEvictionSpreadLogic.h"

#include <cstring>
#include <string>

namespace {
namespace frame = obng::plugin::cell_pump;
namespace ces = obng::engine::world::cell_eviction_spread;
namespace image = obng::tests::exe_image;
using frame::H;
using frame::Byte;
using obng::plugin::BuildEntryPatch;
using obng::plugin::BuildCallPatch;

static_assert(sizeof(void*) == sizeof(H));
constexpr H manager = 0x00B33A10;
constexpr H start = frame::kCall - 6;
constexpr Byte stock[]{0xE8, 0xB3, 0x5C, 0x02, 0x00};
enum class Path { Direct, Tail, Wrapper };
H self, site, calls;
bool inside, observed, outside;

__attribute__((noinline)) void __fastcall Observer(H io, H) {
	site = reinterpret_cast<H>(__builtin_return_address(0));
	const ces::PumpScope guard(inside, site, frame::kReturn);
	++calls;
	self = io;
	observed = inside;
	outside = guard.Outside();
}

bool Original() {
	return frame::Compatible(image::BytesAre) &&
	       image::BytesAre(frame::kCall, stock, sizeof(stock)) &&
	       image::BytesAre(frame::kPump, frame::kPumpBytes, sizeof(frame::kPumpBytes));
}

bool Controls() {
	for (H i = start; i < frame::kReturn + sizeof(frame::suffix); ++i) {
		const bool displacement = i > frame::kCall && i < frame::kReturn;
		const auto probe = [i](H from, const Byte* expected, std::size_t n) {
			return (i < from || i >= from + n) && image::BytesAre(from, expected, n);
		};
		if (frame::Compatible(probe) != displacement) return false;
	}
	return true;
}

bool Install(Path path, Byte* forward) {
	void* code = reinterpret_cast<void*>(image::kTextStart);
	if (mprotect(code, image::kTextSize, PROT_READ | PROT_WRITE)) return false;
	auto* const entry = reinterpret_cast<Byte*>(frame::kPump);
	const H length = sizeof(frame::kPumpBytes);
	if (BuildEntryPatch(entry, length, frame::kPump, reinterpret_cast<H>(&Observer), length) != length) return false;
	auto* const call = reinterpret_cast<Byte*>(frame::kCall);
	if (path == Path::Direct) std::memcpy(call, stock, sizeof(stock));
	else if (BuildCallPatch(call, 5, frame::kCall, reinterpret_cast<H>(forward), 5) != 5) return false;
	// Return after executing the original load, call and following compare.
	*reinterpret_cast<Byte*>(frame::kReturn + sizeof(frame::suffix)) = 0xC3;
	return mprotect(code, image::kTextSize, PROT_READ | PROT_EXEC) == 0 && frame::Compatible(image::BytesAre);
}

bool Trial(Path path, Byte* forward, bool nested) {
	if (!Install(path, forward)) return false;
	const H tag = 0x1234ABCD;
	*reinterpret_cast<H*>(manager) = tag;
	calls = 0;
	inside = nested;
	reinterpret_cast<void(__cdecl*)()>(start)();
	const bool direct = path != Path::Wrapper;
	const H expected = direct ? frame::kReturn : reinterpret_cast<H>(forward) + 5;
	return calls == 1 && self == tag && site == expected && observed == (direct || nested) &&
	       outside != observed && inside == nested;
}

bool Exercise() {
	auto* stubs = static_cast<Byte*>(mmap(nullptr, 4096, PROT_READ | PROT_WRITE,
	                                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
	if (stubs == MAP_FAILED) return false;
	const auto address = reinterpret_cast<H>(stubs);
	bool ok = BuildEntryPatch(stubs, 5, address, frame::kPump, 5) == 5 &&
	          BuildCallPatch(stubs + 8, 5, address + 8, frame::kPump, 5) == 5;
	stubs[13] = 0xC3;
	ok = ok && mprotect(stubs, 4096, PROT_READ | PROT_EXEC) == 0;
	for (bool nested : {false, true}) {
		ok = ok && Trial(Path::Direct, nullptr, nested);
		ok = ok && Trial(Path::Tail, stubs, nested);
		ok = ok && Trial(Path::Wrapper, stubs + 8, nested);
	}
	return munmap(stubs, 4096) == 0 && ok;
}
}  // namespace

int main() {
	std::string file;
	if (!image::Map(&file)) {
		std::puts("SKIP: need the stock EXE via OBNG_ORACLE_EXE");
		return 77;
	}
	if (!Original()) {
		std::puts("FAIL: unexpected original IO call or entry");
		return 1;
	}
	Section("IO pump call context at the original frame continuation");
	Check(Controls(), "all 13 opcode and surrounding bytes required, four displacement bytes free");
	Check(Exercise(), "six original, tail and returning wrapper cases with nested restoration");
	return Failures();
}
