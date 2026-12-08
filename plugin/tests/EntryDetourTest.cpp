// Checks the byte sequences generated for a function-entry detour - the hook
// shape the scene render (dual pass) uses.
//
// Like TrampolineTest, this runs natively: the generation is pure byte
// arithmetic over the addresses passed in. The expected values were worked
// out by hand, not by running the code under test - a rel32 is
// target - (site + 5), reduced modulo 2^32, and each expected byte string
// below carries that arithmetic in a comment.

#include <cstdio>
#include <cstring>

#include "EntryDetour.h"

namespace {

int g_failures = 0;

void Check(bool condition, const char* what) {
	if (condition) {
		std::printf("  ok    %s\n", what);
	} else {
		std::printf("  FAIL  %s\n", what);
		++g_failures;
	}
}

void CheckBytes(const UInt8* actual, const UInt8* expected, UInt32 size, const char* what) {
	for (UInt32 i = 0; i < size; ++i) {
		if (actual[i] != expected[i]) {
			std::printf("  FAIL  %s: byte %u is %02X, expected %02X\n", what, i,
			            actual[i], expected[i]);
			++g_failures;
			return;
		}
	}
	std::printf("  ok    %s\n", what);
}

// The entry this detour was built for: the first two instructions of
// Oblivion's scene render at 0x0040C830.
//
//   push -1              6A FF
//   push 0x9AA163        68 63 A1 9A 00
constexpr UInt32 kEntryAddress = 0x0040C830;
constexpr UInt32 kEntryLength = 7;
const UInt8 kEntryBytes[kEntryLength] = {0x6A, 0xFF, 0x68, 0x63, 0xA1, 0x9A, 0x00};

// Freely chosen, far from the entry so the distances cannot come out right by
// accident.
constexpr UInt32 kTrampolineAddress = 0x20000000;
constexpr UInt32 kReplacementAddress = 0x30000000;

// Addresses only a LargeAddressAware process can hand out. The jump distance
// then exceeds 2 GB and the arithmetic must wrap - see HANDOFF section 5.
constexpr UInt32 kHighTrampolineAddress = 0xC0000000;
constexpr UInt32 kHighReplacementAddress = 0xD0000000;

void TestTrampoline() {
	std::printf("Entry trampoline\n");

	UInt8 buffer[16] = {};
	const UInt32 size = obng::plugin::BuildEntryTrampoline(
		buffer, sizeof(buffer), kTrampolineAddress, kEntryAddress, kEntryBytes,
		kEntryLength);

	Check(size == kEntryLength + 5, "trampoline is the entry plus one jump");

	// The way back in jumps to 0x0040C837, the first byte the patch does not
	// touch. The jump sits at 0x20000007, so its rel32 is
	// 0x0040C837 - 0x2000000C = 0xE040C82B (mod 2^32).
	const UInt8 expected[12] = {0x6A, 0xFF, 0x68, 0x63, 0xA1, 0x9A, 0x00,
	                            0xE9, 0x2B, 0xC8, 0x40, 0xE0};
	CheckBytes(buffer, expected, sizeof(expected), "entry bytes, then jmp past the patch");
}

void TestPatch() {
	std::printf("Entry patch\n");

	UInt8 buffer[8] = {};
	const UInt32 size = obng::plugin::BuildEntryPatch(buffer, sizeof(buffer), kEntryAddress,
	                                               kReplacementAddress, kEntryLength);

	Check(size == kEntryLength, "patch covers exactly the displaced entry");

	// jmp rel32 at 0x0040C830: 0x30000000 - 0x0040C835 = 0x2FBF37CB. The two
	// displaced bytes beyond the jump become nops - a torn instruction must
	// not survive, even one nothing should ever jump into.
	const UInt8 expected[7] = {0xE9, 0xCB, 0x37, 0xBF, 0x2F, 0x90, 0x90};
	CheckBytes(buffer, expected, sizeof(expected), "jmp to the replacement, nop padded");
}

void TestExactlyFiveBytes() {
	std::printf("A five byte entry needs no padding\n");

	// An entry of exactly one jump's length: legal, and the patch must not
	// write a single nop.
	const UInt8 entry[5] = {0x6A, 0xFF, 0x90, 0x90, 0x90};
	UInt8 patch[8] = {};
	const UInt32 patchSize = obng::plugin::BuildEntryPatch(patch, sizeof(patch), kEntryAddress,
	                                                    kReplacementAddress, 5);
	Check(patchSize == 5, "patch is the jump alone");
	const UInt8 expectedPatch[5] = {0xE9, 0xCB, 0x37, 0xBF, 0x2F};
	CheckBytes(patch, expectedPatch, sizeof(expectedPatch), "no nops appended");

	UInt8 trampoline[16] = {};
	const UInt32 trampolineSize = obng::plugin::BuildEntryTrampoline(
		trampoline, sizeof(trampoline), kTrampolineAddress, kEntryAddress, entry, 5);
	Check(trampolineSize == 10, "trampoline is five bytes plus one jump");

	// Jumps to 0x0040C835 from 0x20000005: 0x0040C835 - 0x2000000A = 0xE040C82B.
	const UInt8 expectedTrampoline[10] = {0x6A, 0xFF, 0x90, 0x90, 0x90,
	                                      0xE9, 0x2B, 0xC8, 0x40, 0xE0};
	CheckBytes(trampoline, expectedTrampoline, sizeof(expectedTrampoline),
	           "way back in lands after five bytes");
}

void TestLargeAddressAware() {
	std::printf("Above 2 GB the displacement wraps\n");

	// Trampoline at 0xC0000000, jumping down to 0x0040C837. The distance is
	// far outside a signed rel32's range read as a number; as a UInt32 it is
	// 0x0040C837 - 0xC000000C = 0x4040C82B, and EIP arithmetic wraps the same
	// way. Switching the generation to int32 arithmetic, or adding a range
	// check, breaks exactly this case - see TestLargeAddressAware in
	// TrampolineTest.cpp, which guards the same property for the camera hook.
	UInt8 buffer[16] = {};
	const UInt32 size = obng::plugin::BuildEntryTrampoline(
		buffer, sizeof(buffer), kHighTrampolineAddress, kEntryAddress, kEntryBytes,
		kEntryLength);
	Check(size == 12, "high trampoline still fits");
	const UInt8 expected[12] = {0x6A, 0xFF, 0x68, 0x63, 0xA1, 0x9A, 0x00,
	                            0xE9, 0x2B, 0xC8, 0x40, 0x40};
	CheckBytes(buffer, expected, sizeof(expected), "jump down from a high trampoline");

	// And the patch jumping up: 0xD0000000 - 0x0040C835 = 0xCFBF37CB.
	UInt8 patch[8] = {};
	const UInt32 patchSize = obng::plugin::BuildEntryPatch(
		patch, sizeof(patch), kEntryAddress, kHighReplacementAddress, kEntryLength);
	Check(patchSize == kEntryLength, "patch to a high replacement still fits");
	const UInt8 expectedPatch[7] = {0xE9, 0xCB, 0x37, 0xBF, 0xCF, 0x90, 0x90};
	CheckBytes(patch, expectedPatch, sizeof(expectedPatch), "jump up from a low entry");
}

void TestRefusals() {
	std::printf("Refusals\n");

	UInt8 buffer[16] = {};

	// Shorter than a jump: there is no way to patch four bytes with a five
	// byte instruction, and pretending otherwise would shred the entry.
	Check(obng::plugin::BuildEntryTrampoline(buffer, sizeof(buffer), kTrampolineAddress,
	                                      kEntryAddress, kEntryBytes, 4) == 0,
	      "trampoline refuses an entry shorter than a jump");
	Check(obng::plugin::BuildEntryPatch(buffer, sizeof(buffer), kEntryAddress,
	                                 kReplacementAddress, 4) == 0,
	      "patch refuses an entry shorter than a jump");

	// A buffer one byte too small. The generation must say no rather than
	// stop early: a truncated jump is a different, valid-looking instruction.
	Check(obng::plugin::BuildEntryTrampoline(buffer, 11, kTrampolineAddress, kEntryAddress,
	                                      kEntryBytes, kEntryLength) == 0,
	      "trampoline refuses a buffer one byte short");
	Check(obng::plugin::BuildEntryPatch(buffer, 6, kEntryAddress, kReplacementAddress,
	                                 kEntryLength) == 0,
	      "patch refuses a buffer one byte short");
}

void TestCallPatch() {
	std::printf("Call-site patch\n");

	// The particle draw's device call (0x007667F6): mov eax,[ecx+148h]; call
	// eax - eight bytes - becomes call <replacement> and three nops.
	// call rel32 at 0x007667F6: 0x30000000 - 0x007667FB = 0x2F899805.
	UInt8 buffer[8] = {};
	const UInt32 size = obng::plugin::BuildCallPatch(buffer, sizeof(buffer), 0x007667F6u, kReplacementAddress, 8);
	Check(size == 8, "the patch covers exactly the displaced bytes");
	const UInt8 expected[8] = {0xE8, 0x05, 0x98, 0x89, 0x2F, 0x90, 0x90, 0x90};
	CheckBytes(buffer, expected, sizeof(expected), "call to the replacement, nop padded");

	UInt8 exact[5] = {};
	Check(obng::plugin::BuildCallPatch(exact, sizeof(exact), 0x007667F6u, kReplacementAddress, 5) == 5 && exact[0] == 0xE8,
	      "exactly five bytes: the call alone");
	Check(obng::plugin::BuildCallPatch(buffer, sizeof(buffer), 0x007667F6u, kReplacementAddress, 4) == 0, "refuses a site shorter than a call");
	Check(obng::plugin::BuildCallPatch(buffer, 7, 0x007667F6u, kReplacementAddress, 8) == 0, "refuses a buffer one byte short");
}

// Menu::GetXML 0x00585220 behind another plugin's detour: the thunk at the first byte that detour left (0x00585226)
// pops what the entry pushed and jumps to the replacement; the original is the entry and the next instruction, then
// a jump past both.
void TestBehindThunk() {
	const UInt8 undo[] = {0x5F, 0x5E};  // pop edi; pop esi
	UInt8 buffer[16] = {};
	const UInt32 size = obng::plugin::BuildBehindThunk(buffer, sizeof(buffer), 0x30000000u, undo, sizeof(undo), 0x30001000u);
	Check(size == 7, "the undo bytes and one jump");
	const UInt8 expected[7] = {0x5F, 0x5E, 0xE9, 0xF9, 0x0F, 0x00, 0x00};  // 0x30001000 - (0x30000002 + 5)
	CheckBytes(buffer, expected, sizeof(expected), "pops, then the jump to the replacement");
	Check(obng::plugin::BuildBehindThunk(buffer, 6, 0x30000000u, undo, sizeof(undo), 0x30001000u) == 0, "refuses a buffer one byte short");
	Check(obng::plugin::BuildBehindThunk(buffer, sizeof(buffer), 0x30000000u, undo, 0, 0x30001000u) == 0, "refuses nothing to undo");
	Check(obng::plugin::BuildBehindThunk(buffer, sizeof(buffer), 0x30000000u, nullptr, 2, 0x30001000u) == 0, "refuses no undo bytes");

	// The original for that case: the six entry bytes and the push after them, then a jump to 0x0058522B.
	const UInt8 whole[] = {0x56, 0x57, 0x8B, 0x7C, 0x24, 0x0C, 0x68, 0x7C, 0x20, 0xA3, 0x00};
	UInt8 trampoline[32] = {};
	const UInt32 made = obng::plugin::BuildEntryTrampoline(trampoline, sizeof(trampoline), 0x30002000u, 0x00585220u, whole, sizeof(whole));
	Check(made == 16 && trampoline[11] == 0xE9, "the original: eleven bytes of the game's and a jump");
	UInt32 rel = 0;
	std::memcpy(&rel, trampoline + 12, 4);
	Check(0x30002000u + 16 + rel == 0x0058522Bu, "the jump lands on the first byte the patch behind did not touch");
}

}  // namespace

int main() {
	TestBehindThunk();
	TestCallPatch();
	TestTrampoline();
	TestPatch();
	TestExactlyFiveBytes();
	TestLargeAddressAware();
	TestRefusals();

	if (g_failures != 0) {
		std::printf("%d FAILURES\n", g_failures);
		return 1;
	}
	std::printf("all ok\n");
	return 0;
}
