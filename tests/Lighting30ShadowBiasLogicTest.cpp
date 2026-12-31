// Every flow of the actor shadow's depth bias (src/engine/render/Lighting30ShadowBiasLogic.h): the key, the two values,
// and the rule that finds the one to change - with the programs it must leave alone and streams that do not hold
// together. The programs here are built token by token; the game's own are tried in all its packages outside the tests
// (knowledge/lighting-passes.md, "The one-pass shadow's distance").

#include <cstring>
#include <string>
#include <vector>

#include "Check.h"
#include "engine/render/Lighting30ShadowBiasLogic.h"

using namespace obng::engine::render::lighting30_shadow_bias;
using namespace obng::test;

namespace {

using Tokens = std::vector<std::uint32_t>;

constexpr std::uint32_t kPs2x = 0xFFFF0201, kMov = 1;

std::uint32_t Bits(float value) {
	std::uint32_t bits;
	std::memcpy(&bits, &value, sizeof(bits));
	return bits;
}

struct Named {
	const char* name;
	std::uint32_t set, number;
};

// A program's version and the constant table as the compiler writes it: the header, a record a constant, the names.
Tokens Start(const std::vector<Named>& constants) {
	std::vector<unsigned char> bytes(28 + constants.size() * 20, 0);
	auto dword = [&](std::size_t at, std::uint32_t value) { std::memcpy(bytes.data() + at, &value, 4); };
	auto word = [&](std::size_t at, std::uint32_t value) { std::memcpy(bytes.data() + at, &value, 2); };
	dword(0, 28);
	dword(12, static_cast<std::uint32_t>(constants.size()));
	dword(16, 28);
	for (std::size_t i = 0; i < constants.size(); ++i) {
		const std::size_t record = 28 + i * 20;
		const std::string name = constants[i].name;
		dword(record, static_cast<std::uint32_t>(bytes.size()));
		word(record + 4, constants[i].set);
		word(record + 6, constants[i].number);
		word(record + 8, 1);
		bytes.insert(bytes.end(), name.begin(), name.end());
		bytes.push_back(0);
	}
	while (bytes.size() % 4 != 0) {
		bytes.push_back(0xAB);
	}
	Tokens program{kPs2x, 0, clip::kConstantTable};
	program.resize(3 + bytes.size() / 4);
	std::memcpy(program.data() + 3, bytes.data(), bytes.size());
	program[1] = clip::kComment | (static_cast<std::uint32_t>(program.size() - 2) << 16);
	return program;
}

void Define(Tokens& to, std::uint32_t number, std::uint32_t x, std::uint32_t y, std::uint32_t z, std::uint32_t w) {
	to.insert(to.end(), {clip::kDef | (5u << 24), 0xA00F0000u | number, x, y, z, w});
}

void Mov(Tokens& to, std::uint32_t source) {
	to.insert(to.end(), {kMov | (2u << 24), 0x800F0000u, source});
}

Tokens& End(Tokens& program) {
	program.push_back(clip::kEnd);
	return program;
}

Found Find(const Tokens& program) {
	return FindBias(program.data(), program.size());
}

const std::vector<Named> kShadowTable = {{"LightData", clip::kFloatSet, 10}, {"BaseMap", kSamplerSet, 0}, {"ShadowMap", kSamplerSet, 2}};

// SM3023.pso's beginning: the bias is the second constant's first value.
Tokens ShadowProgram() {
	Tokens program = Start(kShadowTable);
	Define(program, 0, Bits(0.5f), Bits(1.0f), Bits(15.0f), Bits(-0.0f));
	Define(program, 1, Bits(-0.00390625f), Bits(0.01f), Bits(0.02f), Bits(-0.01f));
	Mov(program, 0x90E40000u);
	return End(program);
}

}  // namespace

int main() {
	Section("The key");
	Check(On(Shipped(), true), "on without a key");
	Check(!On(1, false) && !On(0, true) && !On(-1, true), "off without Lighting30Kinds, and with 0");

	Section("The two values");
	Check(kOnePassBias == Bits(-1.0f / 256.0f) && kGameBias == Bits(-1.0f / 5120.0f), "-1/256 and -1/5120, bit for bit");

	Section("The shadow program");
	Tokens shadow = ShadowProgram();
	const Found found = Find(shadow);
	Check(found.outcome == Outcome::kFix && shadow[found.at] == kOnePassBias, "its bias is found");
	Check(shadow[found.at + 1] == Bits(0.01f) && shadow[found.at - 2] == (clip::kDef | (5u << 24)), "in the defined constant's first value");
	shadow[found.at] = kGameBias;
	Check(Find(shadow).outcome == Outcome::kNoBias, "once changed there is nothing left to change");
	for (std::uint32_t place = 0; place < 4; ++place) {
		std::uint32_t values[4] = {Bits(0.5f), Bits(1.0f), Bits(0.25f), Bits(0.0f)};
		values[place] = kOnePassBias;
		Tokens program = Start(kShadowTable);
		Define(program, 7, values[0], values[1], values[2], values[3]);
		const Found any = Find(End(program));
		Check(any.outcome == Outcome::kFix && program[any.at] == kOnePassBias, "each of a constant's four values is looked at");
	}

	Section("Programs left alone");
	Tokens noMap = Start({{"LightData", clip::kFloatSet, 10}, {"BaseMap", kSamplerSet, 0}});
	Define(noMap, 1, kOnePassBias, 0, 0, 0);
	Check(Find(End(noMap)).outcome == Outcome::kOther, "one that reads no shadow map");
	Tokens floatName = Start({{"ShadowMap", clip::kFloatSet, 2}});
	Define(floatName, 1, kOnePassBias, 0, 0, 0);
	Check(Find(End(floatName)).outcome == Outcome::kOther, "a float constant of that name is no shadow map");
	Tokens tree = Start(kShadowTable);
	Define(tree, 0, Bits(-0.02f), Bits(0.02f), Bits(-0.0001953125f), Bits(-0.0039062f));
	Check(Find(End(tree)).outcome == Outcome::kNoBias, "a shadow map read without that very value, a near one included");
	Tokens twice = Start(kShadowTable);
	Define(twice, 0, kOnePassBias, 0, 0, 0);
	Define(twice, 1, 0, kOnePassBias, 0, 0);
	Check(Find(End(twice)).outcome == Outcome::kSeveral, "the value defined twice: not known which");
	Tokens elsewhere = Start(kShadowTable);
	Mov(elsewhere, kOnePassBias);
	Check(Find(End(elsewhere)).outcome == Outcome::kNoBias, "the same bits outside a defined constant do not count");
	Tokens behind = Start(kShadowTable);
	End(behind);
	Define(behind, 1, kOnePassBias, 0, 0, 0);
	Check(Find(behind).outcome == Outcome::kNoBias, "nor behind the program's end");

	Section("Streams that do not hold together");
	Check(FindBias(nullptr, 0).outcome == Outcome::kOther, "no program");
	const Tokens whole = ShadowProgram();
	bool inside = true;
	for (std::size_t count = 0; count < whole.size(); ++count) {
		const Found cut = FindBias(whole.data(), count);
		inside = inside && (cut.outcome != Outcome::kFix || cut.at < count);
	}
	Check(inside, "a program cut short anywhere: never a place past its end");
	return Failures();
}
