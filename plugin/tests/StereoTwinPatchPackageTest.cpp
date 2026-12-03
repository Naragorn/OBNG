// The second eye's twin against the game's own programs: every vertex
// shader of a shader package (Data/Shaders/shaderpackageNNN.sdp of the
// installed game; not in Git, the game's files stay out of it) goes through
// PatchStereoTwin. In package 004, the one both games load, every program
// must get a twin except the grass's instanced ones; every twin must walk,
// have one instruction more, fit its version's slots, and equal its original
// but for the moved position writes and the add.
//
//   StereoTwinPatchPackageTest [package.sdp]
//
// Without an argument: $OBNG_SHADER_PACKAGE, else package 004 under the Steam
// default of $HOME. No package there: the test says so and returns 77
// (skipped). The package's layout: three dwords (100, the entry count, the
// data size), then per entry a name of 0x100 bytes, a dword size and the
// byte code.

#include "Check.h"
#include "StereoTwinPatchLogic.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

namespace st = obng::plugin::stereo_twin;
using Code = std::vector<std::uint32_t>;

namespace {

std::string PackagePath(int argc, char** argv) {
	if (argc > 1) {
		return argv[1];
	}
	if (const char* env = std::getenv("OBNG_SHADER_PACKAGE")) {
		return env;
	}
	const char* home = std::getenv("HOME");
	return home != nullptr ? std::string(home) + "/.local/share/Steam/steamapps/common/Oblivion/Data/Shaders/shaderpackage004.sdp" : std::string();
}

std::size_t Instructions(const Code& code) {
	std::size_t n = 0;
	st::ForInstructions(code.data(), code.size(), [&](const st::Instruction& in) { n += in.opcode != st::kOpComment ? 1 : 0; });
	return n;
}

// The twin is its original but for the destinations moved off oPos (now rT,
// mask kept) and the four tokens of the add before the end token.
bool TwinMatches(const Code& code, const Code& twin, const st::Patch& patch) {
	std::size_t end = 0;
	std::size_t moved = 0;
	bool same = true;
	st::ForInstructions(code.data(), code.size(), [&](const st::Instruction& in) {
		end = in.at + in.tokens;
		for (std::size_t i = in.at; i < end; ++i) {
			if (twin[i] == code[i]) {
				continue;
			}
			const bool movedHere = i == in.at + 1 && st::IsPosition(code[i]) && st::RegisterType(twin[i]) == st::kTypeTemp &&
			                       st::RegisterNumber(twin[i]) == patch.tempRegister && ((twin[i] ^ code[i]) & 0x000F0000u) == 0;
			moved += movedHere ? 1 : 0;
			same = same && movedHere;
		}
	});
	return same && moved == patch.positionWrites && twin.size() == end + 5 && twin.back() == st::kEndToken &&
	       Instructions(twin) == Instructions(code) + 1;
}

}  // namespace

int main(int argc, char** argv) {
	const std::string path = PackagePath(argc, argv);
	std::ifstream file(path, std::ios::binary);
	if (!file) {
		std::printf("SKIPPED: no shader package at \"%s\" (give one as the argument or in OBNG_SHADER_PACKAGE)\n", path.c_str());
		return 77;
	}
	const std::vector<char> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	std::uint32_t head[3] = {};
	std::memcpy(head, bytes.data(), bytes.size() >= sizeof(head) ? sizeof(head) : 0);
	std::printf("  %s: %u entries\n", path.c_str(), head[1]);
	std::map<std::string, std::uint32_t> verdicts;
	std::uint32_t vertexShaders = 0, patched = 0, unexpected = 0, badTwins = 0, badCopies = 0, mostSlots[3] = {};
	std::size_t at = sizeof(head);
	for (std::uint32_t entry = 0; entry < head[1] && at + 0x104 <= bytes.size(); ++entry) {
		const std::string name(bytes.data() + at, strnlen(bytes.data() + at, 0x100));
		std::uint32_t size = 0;
		std::memcpy(&size, bytes.data() + at + 0x100, sizeof(size));
		at += 0x104;
		if (at + size > bytes.size()) {
			break;
		}
		Code code(size / 4);
		std::memcpy(code.data(), bytes.data() + at, code.size() * 4);
		at += size;
		if (name.size() < 4 || name.compare(name.size() - 4, 4, ".vso") != 0) {
			continue;
		}
		++vertexShaders;
		Code twin;
		const st::Patch patch = st::PatchStereoTwin(code.data(), code.size(), st::kDefaultEyeRegister, &twin);
		++verdicts[st::VerdictName(patch.verdict)];
		if (patch.verdict != st::Verdict::kPatched) {
			if (patch.verdict != st::Verdict::kInstanced) {
				++unexpected;
				std::printf("  %s: %s\n", name.c_str(), st::VerdictName(patch.verdict));
			}
			continue;
		}
		++patched;
		const std::uint32_t major = st::Major(code[0]);
		mostSlots[major < 3 ? major : 0] = patch.slots > mostSlots[major < 3 ? major : 0] ? patch.slots : mostSlots[major < 3 ? major : 0];
		if (!TwinMatches(code, twin, patch) || patch.slots + 1 > st::SlotLimit(major)) {
			++badTwins;
			std::printf("  %s: the twin is not its original with the position moved and the add\n", name.c_str());
		}
		Code copy;
		const bool cloned = st::CloneProgram(code.data(), code.size(), &copy);
		const st::Patch again = cloned ? st::PatchStereoTwin(copy.data(), copy.size(), st::kDefaultEyeRegister, nullptr) : st::Patch{};
		if (!cloned || copy.size() != code.size() + 2 || std::memcmp(copy.data(), code.data(), (code.size() - 1) * 4) != 0 ||
		    again.verdict != st::Verdict::kPatched || again.positionWrites != patch.positionWrites || again.slots != patch.slots) {
			++badCopies;
			std::printf("  %s: the copy is not its original plus a comment\n", name.c_str());
		}
	}
	std::printf("  %u vertex programs, %u with a twin; the most slots: %u in 1.x, %u in 2.x\n", vertexShaders, patched, mostSlots[1], mostSlots[2]);
	for (const auto& [verdict, count] : verdicts) {
		std::printf("    %-48s %u\n", verdict.c_str(), count);
	}
	Section("Every program gets a twin but the instanced grass, and every twin is its original plus the add");
	Check(vertexShaders > 0, "the package has vertex programs");
	Check(unexpected == 0, "no refusal but the instanced grass");
	Check(badTwins == 0, "every twin walks, has one instruction more, fits its slots and changes only the position writes");
	Check(badCopies == 0, "every copy for the clone mode is its original with a comment before the end token, and scans the same");
	return Failures();
}
