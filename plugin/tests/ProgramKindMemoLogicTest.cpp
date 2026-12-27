// The memo of program kinds (plugin/src/ProgramKindMemoLogic.h): asked once
// per object, a stereo twin classified by its original's code, the zero
// object, slots that collide, and the full table - with recording fakes for
// the twin lookup and the classification.

#include "Check.h"
#include "ProgramKindMemoLogic.h"

#include <cstdint>
#include <string>

namespace di = obng::plugin::draw_instancing;

namespace {

std::string g_asked;  // the objects classify was asked for, in order

// The twin 0x2000's original is 0x1000; every other object stands for itself.
std::uint32_t OriginalOf(std::uint32_t object) {
	return object == 0x2000u ? 0x1000u : object;
}

// Kind 6 for 0x1000 (the original), 1 for anything else; notes the call.
std::uint8_t Classify(std::uint32_t object) {
	g_asked += std::to_string(object) + ";";
	return object == 0x1000u ? 6 : 1;
}

std::uint8_t Ask(di::ProgramMemo (&memo)[di::kProgramMemos], std::uint32_t object) {
	return di::MemoisedKind(memo, object, OriginalOf, Classify);
}

void TestOnce() {
	Section("Asked once per object");
	di::ProgramMemo memo[di::kProgramMemos] = {};
	g_asked.clear();
	Check(Ask(memo, 0) == 0 && g_asked.empty(), "the zero object (no program bound): kind 0, nothing asked");
	Check(Ask(memo, 0x1000) == 6 && g_asked == "4096;", "a program seen for the first time: classified by its own code");
	Check(Ask(memo, 0x1000) == 6 && g_asked == "4096;", "seen again: the memo's kind, not asked again");
	Check(Ask(memo, 0x3000) == 1 && g_asked == "4096;12288;", "another program: classified by its own code");
}

void TestTwin() {
	Section("A stereo twin: its original's kind");
	di::ProgramMemo memo[di::kProgramMemos] = {};
	g_asked.clear();
	Check(Ask(memo, 0x2000) == 6 && g_asked == "4096;", "the twin seen first: classified by its original's code (the kind 6), not by its own");
	Check(Ask(memo, 0x2000) == 6 && g_asked == "4096;", "the twin again: from the memo");
	Check(Ask(memo, 0x1000) == 6 && g_asked == "4096;4096;", "the original seen after its twin: an object of its own, classified once, the same kind");
	Check(Ask(memo, 0x1000) == 6 && Ask(memo, 0x2000) == 6 && g_asked == "4096;4096;", "both from the memo after that");
}

void TestCollisions() {
	Section("Objects whose slots collide");
	di::ProgramMemo memo[di::kProgramMemos] = {};
	g_asked.clear();
	const std::uint32_t a = 0x10;                            // slot 1
	const std::uint32_t b = 0x10 + 16 * di::kProgramMemos;   // slot 1 as well
	Check(Ask(memo, a) == 1 && Ask(memo, b) == 1 && g_asked == "16;4112;", "two objects with one start slot: each classified once");
	Check(Ask(memo, a) == 1 && Ask(memo, b) == 1 && g_asked == "16;4112;", "both found again: the second one probed past the first");
}

void TestFull() {
	Section("The full table");
	di::ProgramMemo memo[di::kProgramMemos] = {};
	for (std::uint32_t i = 1; i <= di::kProgramMemos; ++i) {
		Ask(memo, 0x100000u + 16 * i);
	}
	g_asked.clear();
	Check(Ask(memo, 0x100000u + 16) == 1 && g_asked.empty(), "full: an object it holds still comes from the memo");
	const std::uint32_t outside = 0x900000;
	Check(Ask(memo, outside) == 1 && Ask(memo, outside) == 1 && g_asked == "9437184;9437184;", "full: an object it cannot hold is classified every time");
	Check(Ask(memo, 0x2000) == 6 && g_asked == "9437184;9437184;4096;", "full: a twin outside it still gets its original's kind");
}

}  // namespace

int main() {
	TestOnce();
	TestTwin();
	TestCollisions();
	TestFull();
	return Failures();
}
