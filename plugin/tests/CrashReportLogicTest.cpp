// What a crash's lines say and who gets the crash afterwards (plugin/src/CrashReportLogic.h).

#include <string>

#include "Check.h"
#include "CrashReportLogic.h"

using namespace obng::plugin::crash_report;

namespace {

std::string Described(std::uint32_t code, std::uint32_t parameters, std::uint32_t kind, std::uint32_t address, std::size_t size = 96) {
	char out[96];
	DescribeException(code, parameters, kind, address, out, size);
	return out;
}

void Texts() {
	Section("DescribeException");
	Check(Described(0xC0000005, 2, 0, 0x0A) == "access violation reading 0000000A", "a read");
	Check(Described(0xC0000005, 2, 1, 0x10) == "access violation writing 00000010", "a write");
	Check(Described(0xC0000005, 2, 8, 0xDEADBEEF) == "access violation executing DEADBEEF", "a jump into nothing");
	Check(Described(0xC0000005, 2, 5, 1) == "access violation" && Described(0xC0000005, 0, 0, 0) == "access violation", "an unknown kind, no parameters");
	Check(Described(0xC00000FD, 2, 1, 1) == "stack overflow", "another exception's parameters are not a read or a write");
	Check(Described(0x12345678, 0, 0, 0) == "exception", "an unknown code");
	Check(Described(0xC0000005, 2, 0, 0x0A, 8) == "access ", "cut to the room there is");
}

bool Call(std::uint8_t a, std::uint8_t b, std::uint8_t c, std::uint8_t d, std::uint8_t e, std::uint8_t f, std::uint8_t g) {
	const std::uint8_t bytes[kBytesBefore] = {a, b, c, d, e, f, g};
	return EndsInCall(bytes);
}

void Calls() {
	Section("EndsInCall: the bytes before a return address");
	Check(Call(0x90, 0x90, 0xE8, 0x8B, 0xE5, 0xFF, 0xFF), "call rel32 (0x0040F270, the main loop's step)");
	Check(Call(0, 0, 0, 0, 0, 0xFF, 0xD0) && Call(0, 0, 0, 0, 0, 0xFF, 0xD4), "call eax, call esp");
	Check(Call(0, 0, 0, 0, 0, 0xFF, 0x12) && Call(0, 0, 0, 0, 0xFF, 0x14, 0x81), "call [edx], call [ecx+eax*4]");
	Check(Call(0, 0, 0, 0, 0xFF, 0x52, 0x08) && Call(0, 0, 0, 0xFF, 0x54, 0x24, 0x08), "call [edx+8], call [esp+8]");
	Check(Call(0, 0xFF, 0x15, 0x34, 0x12, 0xA2, 0x00) && Call(0, 0xFF, 0x92, 0x50, 0x01, 0, 0) && Call(0xFF, 0x94, 0x81, 0, 1, 0, 0), "call [00A21234], call [edx+150], call [ecx+eax*4+100]");
	Check(Call(0xFF, 0x14, 0x85, 0x34, 0x12, 0xA2, 0x00), "call [eax*4+00A21234]");
	Check(!Call(0, 0, 0, 0, 0, 0xFF, 0x15) && !Call(0, 0, 0, 0, 0, 0xFF, 0x14), "an address in the middle of one");
	Check(!Call(0, 0, 0, 0, 0, 0xFF, 0xE0) && !Call(0, 0, 0, 0, 0, 0xFF, 0x32) && !Call(0x5C, 0, 0x68, 0, 0x6F, 0, 0x6D), "a jump, a push, a text");
}

void Turns() {
	Section("Arrive: one report, and every thread's visits counted for itself");
	Gate gate;
	const Turn first = Arrive(gate, 100);
	Check(first.task == Task::kReport && first.visit == 0, "the first crash is written");
	const Turn other = Arrive(gate, 200);
	Check(other.task == Task::kWait && other.visit == 0, "another thread's waits for it");
	const Turn back = Arrive(gate, 100);
	Check(back.task == Task::kNone && back.visit == 1, "the chain back to OBNG writes nothing");
	Check(Arrive(gate, 200).visit == 1 && Arrive(gate, 100).visit == 2, "each by its own count");
	Gate full;
	for (std::uint32_t i = 1; i <= kThreads; ++i) {
		Arrive(full, i);
	}
	const Turn beyond = Arrive(full, kThreads + 1);
	Check(beyond.task == Task::kNone && Next(beyond.visit, 1, 2) == 0, "more threads than places: on to Windows");
	Check(Arrive(full, kThreads).visit == 1, "the last place is still found");
}

void Chain() {
	Section("Next: every filter once, none twice");
	Check(Next(0, 0, 0) == 0, "nobody else has one");
	Check(Next(0, 0, 7) == 7 && Next(1, 0, 7) == 0, "only one from before OBNG; it is not asked again");
	Check(Next(0, 9, 7) == 9 && Next(1, 9, 7) == 7 && Next(2, 9, 7) == 0, "a later one that calls OBNG's again: then the one from before");
	Check(Next(0, 9, 0) == 9 && Next(1, 9, 0) == 0, "a later one only");
}

}  // namespace

int main() {
	Texts();
	Calls();
	Turns();
	Chain();
	return Failures();
}
