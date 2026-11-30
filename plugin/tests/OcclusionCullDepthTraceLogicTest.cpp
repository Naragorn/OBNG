// [Probe] OcclusionCullDepthTrace (plugin/src/OcclusionCullDepthTraceLogic.h): which eye pass is traced, which
// stack words count as return sites of the game's code, which device calls of a traced pass get a line, and the line.

#include "Check.h"
#include "OcclusionCullDepthTraceLogic.h"

#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace dt = obng::plugin::occlusion_cull::depth_trace;

namespace {

struct Code {
	std::map<std::uint32_t, std::vector<std::uint8_t>> before;
	const std::uint8_t* operator()(std::uint32_t address) const {
		const auto found = before.find(address);
		return found == before.end() ? nullptr : found->second.data();
	}
};

bool After(std::initializer_list<int> tail) {
	std::uint8_t bytes[7] = {0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
	int at = 7 - static_cast<int>(tail.size());
	for (int b : tail) {
		bytes[at++] = static_cast<std::uint8_t>(b);
	}
	return dt::AfterCall(bytes);
}

dt::Draw Counted(std::uint32_t far, std::uint32_t unwritten) {
	dt::Draw d;
	d.zEnable = 1;
	d.zWrite = 1;
	d.colourWrite = 0xF;
	d.target = 0x1000;
	d.depthSurface = 0x2000;
	d.pixels[0] = far;
	d.pixels[1] = unwritten;
	d.read[0] = d.read[1] = true;
	return d;
}

}  // namespace

int main() {
	Section("The traced passes: off at 0, one in `every` from `from`, no more than asked");
	{
		dt::Settings s;
		Check(!dt::Due(300, s, 0), "passes 0: never");
		s.passes = 2;
		Check(dt::Due(300, s, 0), "a multiple of every");
		Check(!dt::Due(301, s, 0), "not between");
		Check(!dt::Due(600, s, 2), "the asked number is done");
		s.from = 500;
		Check(!dt::Due(300, s, 0), "before from");
		Check(dt::Due(600, s, 1), "after from");
		s.every = 0;
		Check(!dt::Due(600, s, 0), "every 0 traces nothing");
	}

	Section("Return sites: the bytes before the address end a call");
	Check(After({0xE8, 1, 2, 3, 4}), "call rel32");
	Check(After({0xFF, 0x15, 1, 2, 3, 4}), "call [abs32]");
	Check(After({0xFF, 0xD0}), "call eax");
	Check(After({0xFF, 0xD7}), "call edi");
	Check(After({0xFF, 0x12}), "call [edx]");
	Check(!After({0xFF, 0x14}), "FF 14 needs a SIB byte: not a two-byte call");
	Check(After({0xFF, 0x52, 0x10}), "call [edx+10h]");
	Check(After({0xFF, 0x54, 0x24, 0x10}), "call [esp+10h]");
	Check(After({0xFF, 0x90, 1, 2, 3, 4}), "call [eax+disp32]");
	Check(!After({0xFF, 0x30}), "push [eax] is FF /6");
	Check(!After({0x8B, 0xC1}), "mov eax,ecx");
	Check(!After({0xFF, 0xE0}), "jmp eax is FF /4");

	Section("The stack scan: only words in the game's code after a call, the first `max`");
	{
		Code code;
		const std::uint8_t call[7] = {0x90, 0x90, 0xE8, 0, 0, 0, 0};
		const std::uint8_t plain[7] = {0x90, 0x90, 0x90, 0x90, 0x90, 0x8B, 0xC1};
		code.before[0x00707370] = std::vector<std::uint8_t>(call, call + 7);
		code.before[0x0070AB40] = std::vector<std::uint8_t>(plain, plain + 7);
		code.before[0x007AE070] = std::vector<std::uint8_t>(call, call + 7);
		code.before[0x0040D4D0] = std::vector<std::uint8_t>(call, call + 7);
		const std::uint32_t words[] = {0x12345678, 0x00707370, 0x0070AB40, 0x00B02000, 0x007AE070, 0x00401003, 0x0040D4D0, 0x00500000};
		std::uint32_t out[4] = {};
		const std::uint32_t found = dt::Sites(words, 8, code, out, 4);
		Check(found == 3, "three sites: data, a word after no call, an address outside the code and one without bytes are left out");
		Check(out[0] == 0x00707370 && out[1] == 0x007AE070 && out[2] == 0x0040D4D0, "in the stack's order");
		Check(dt::Sites(words, 8, code, out, 2) == 2, "stops at max");
		Check(dt::Sites(words, 0, code, out, 4) == 0, "no words");
		Check(!dt::InCode(0x00401003) && dt::InCode(0x00401007) && !dt::InCode(dt::kCodeEnd) && dt::InCode(dt::kCodeEnd - 1),
		      "the code's range, seven bytes in so that the bytes before can be read");
	}

	Section("Which calls get a line");
	{
		const dt::Draw a = Counted(1000, 400);
		Check(dt::Worth(nullptr, a), "the pass's first call");
		dt::Draw same = a;
		Check(!dt::Worth(&a, same), "nothing changed");
		dt::Draw covered = Counted(900, 400);
		Check(dt::Worth(&a, covered), "the far count fell");
		dt::Draw written = Counted(1000, 300);
		Check(dt::Worth(&a, written), "the unwritten count fell");
		dt::Draw clear = a;
		clear.call = dt::Call::kClear;
		Check(dt::Worth(&a, clear), "a clear");
		dt::Draw otherTarget = a;
		otherTarget.target = 0x3000;
		Check(dt::Worth(&a, otherTarget), "another render target");
		dt::Draw otherDepth = a;
		otherDepth.depthSurface = 0x4000;
		Check(dt::Worth(&a, otherDepth), "another depth surface");
		dt::Draw unread = a;
		unread.read[1] = false;
		Check(dt::Worth(&a, unread), "a count that could not be read");
		Check(dt::Worth(&unread, a), "the call after one that could not be read");
		dt::Draw depthOnly = a;
		depthOnly.colourWrite = 0;
		Check(dt::Worth(&a, depthOnly), "depth written and no colour");
		depthOnly.zWrite = 0;
		Check(!dt::Worth(&a, depthOnly), "no colour and no depth write: nothing");
		depthOnly.zWrite = 1;
		depthOnly.zEnable = 0;
		Check(!dt::Worth(&a, depthOnly), "the depth test off: no depth written");
	}

	Section("The line");
	{
		const dt::Draw before = Counted(1000, 400);
		dt::Draw d = Counted(880, 400);
		d.call = dt::Call::kIndexed;
		d.primitives = 12;
		d.caller = 0x1234;
		d.sites[0] = 0x00767B40;
		d.sites[1] = 0x007A9820;
		d.siteCount = 2;
		d.passId = 305;
		d.sinceNoted = 3;
		d.inner = true;
		std::strcpy(d.name, "PrisonGate01:3");
		d.port[2] = 4036;
		d.port[3] = 3376;
		char line[900];
		dt::Format(7, 42, d, &before, "OBNG.dll", line, sizeof(line));
		const std::string s = line;
		Check(s.find("pass 7 call 42 DrawIndexedPrimitive 12 from OBNG.dll+1234 [00767B40 007A9820] (inner pass)") != std::string::npos,
		      "the call, its caller and the sites");
		Check(s.find("0.99: 880 (-120), 1: 400") != std::string::npos, "the counts with the change of the one that changed");
		Check(s.find("\"PrisonGate01:3\" pass id 305, draw 3 since announced") != std::string::npos, "the geometry");
		Check(s.find("port 0,0 4036x3376 z 0.00..1.00") != std::string::npos, "the port");
		dt::Draw unread = d;
		unread.read[0] = false;
		unread.inner = false;
		unread.call = dt::Call::kClear;
		dt::Format(7, 43, unread, nullptr, "d3d9.dll", line, sizeof(line));
		const std::string u = line;
		Check(u.find("0.99: not read, 1: 400") != std::string::npos && u.find("(inner pass)") == std::string::npos && u.find("Clear") != std::string::npos,
		      "a count not read, no change without a call before, a clear");
		Check(std::string(dt::CallName(dt::Call::kDraw)) == "DrawPrimitive" && std::string(dt::CallName(dt::Call::kDrawUp)) == "DrawPrimitiveUP" &&
		          std::string(dt::CallName(dt::Call::kIndexedUp)) == "DrawIndexedPrimitiveUP",
		      "the other calls' names");
	}
	return Failures();
}
