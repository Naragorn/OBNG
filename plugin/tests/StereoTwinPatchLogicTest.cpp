// The second eye's twin of a vertex program (plugin/src/StereoTwinPatchLogic.h):
// which byte code gets a twin, the twin's tokens, what it computes - the
// original's position plus the eye register, bit for bit - and every refusal.
// The programs are written here token by token in the shapes the game's have
// (shader model 1 and 2); the game's own are checked by
// StereoTwinPatchPackageTest where the shader package is at hand.

#include "Check.h"
#include "StereoTwinPatchLogic.h"

#include <cstring>
#include <initializer_list>
#include <vector>

namespace st = obng::plugin::stereo_twin;
using Code = std::vector<std::uint32_t>;

namespace {

constexpr std::uint32_t kVs20 = 0xFFFE0200u;
constexpr std::uint32_t kVs11 = 0xFFFE0101u;
constexpr std::uint32_t kVs30 = 0xFFFE0300u;
constexpr std::uint32_t kPs20 = 0xFFFF0200u;
constexpr std::uint32_t kInput = 1;
constexpr std::uint32_t kAddress = 3;
constexpr std::uint32_t kEye = st::kDefaultEyeRegister;

enum : std::uint32_t { kMov = 1, kAdd = 2, kMad = 4, kMul = 5, kDp4 = 9, kExp = 14, kM4x4 = 20, kCall = 25, kLabel = 30, kRet = 28, kSincos = 37 };

// An instruction: shader model 2 counts its parameters in the opcode token, shader model 1 does not.
struct Writer {
	Code* code;
	std::uint32_t major;
	void Op(std::uint32_t opcode, std::initializer_list<std::uint32_t> parameters) {
		code->push_back(opcode | (major >= 2 ? static_cast<std::uint32_t>(parameters.size()) << 24 : 0u));
		code->insert(code->end(), parameters);
	}
};

std::uint32_t Dest(std::uint32_t type, std::uint32_t reg, std::uint32_t mask = 0xF) {
	return 0x80000000u | ((type & 7u) << 28) | ((type & 0x18u) << 8) | (mask << 16) | reg;
}
std::uint32_t Src(std::uint32_t type, std::uint32_t reg, bool relative = false) {
	return 0x80000000u | ((type & 7u) << 28) | ((type & 0x18u) << 8) | (0xE4u << 16) | reg | (relative ? st::kRelativeBit : 0u);
}

struct Constant {
	const char* name;
	std::uint16_t index;
	std::uint16_t count;
};

// A constant table comment as the D3DX compiler lays one out.
void Table(Code* code, std::initializer_list<Constant> constants) {
	std::vector<unsigned char> bytes(4 + 28 + constants.size() * 20);
	std::memcpy(bytes.data(), "CTAB", 4);
	const std::uint32_t head[7] = {28, 0, 0xFFFE0200u, static_cast<std::uint32_t>(constants.size()), 28, 0, 0};
	std::memcpy(bytes.data() + 4, head, sizeof(head));
	std::size_t i = 0;
	for (const Constant& c : constants) {
		const std::uint32_t nameOffset = static_cast<std::uint32_t>(bytes.size() - 4);
		const std::uint16_t fields[4] = {2, c.index, c.count, 0};
		std::memcpy(bytes.data() + 4 + 28 + i * 20, &nameOffset, 4);
		std::memcpy(bytes.data() + 4 + 28 + i * 20 + 4, fields, sizeof(fields));
		bytes.insert(bytes.end(), c.name, c.name + std::strlen(c.name) + 1);
		++i;
	}
	while (bytes.size() % 4 != 0) {
		bytes.push_back(0);
	}
	code->push_back(0xFFFEu | (static_cast<std::uint32_t>(bytes.size() / 4) << 16));
	const std::size_t at = code->size();
	code->resize(at + bytes.size() / 4);
	std::memcpy(code->data() + at, bytes.data(), bytes.size());
}

void Dcl(Writer& w, std::uint32_t input) {
	w.Op(st::kOpDcl, {0x80000000u | input, Dest(kInput, input)});  // usage position / texcoord by index, register
}

void Def(Writer& w, std::uint32_t reg, const float (&values)[4]) {
	w.code->push_back(st::kOpDef | (w.major >= 2 ? 5u << 24 : 0u));
	w.code->push_back(Dest(st::kTypeConst, reg));
	const std::size_t at = w.code->size();
	w.code->resize(at + 4);
	std::memcpy(w.code->data() + at, values, sizeof(values));
}

// vs_2_0: the position as four dp4 of ModelViewProj (c0..c3) with v0, straight into oPos.
Code Dp4Program(std::uint32_t version = kVs20, std::initializer_list<Constant> table = {{"ModelViewProj", 0, 4}}) {
	Code code{version};
	Writer w{&code, st::Major(version)};
	Table(&code, table);
	Dcl(w, 0);
	for (std::uint32_t row = 0; row < 4; ++row) {
		w.Op(kDp4, {Dest(st::kTypeRastOut, 0, 1u << row), Src(st::kTypeConst, row), Src(kInput, 0)});
	}
	code.push_back(st::kEndToken);
	return code;
}

// vs_1_1: a definition whose floats have bit 31 clear, m4x4 into r0, a sum through r1..r3, r0 to oPos.
Code Sm1Program() {
	Code code{kVs11};
	Writer w{&code, 1};
	Table(&code, {{"ModelViewProj", 0, 4}, {"Offset", 8, 1}});
	Dcl(w, 0);
	Def(w, 10, {0.25f, 0.5f, 1.0f, 2.0f});
	w.Op(kM4x4, {Dest(st::kTypeTemp, 0), Src(kInput, 0), Src(st::kTypeConst, 0)});
	w.Op(kMul, {Dest(st::kTypeTemp, 1), Src(st::kTypeConst, 10), Src(st::kTypeConst, 8)});
	w.Op(kMad, {Dest(st::kTypeTemp, 3), Src(st::kTypeTemp, 1), Src(st::kTypeConst, 10), Src(st::kTypeTemp, 0)});
	w.Op(kMov, {Dest(st::kTypeRastOut, 0), Src(st::kTypeTemp, 3)});
	code.push_back(st::kEndToken);
	return code;
}

// vs_2_0 with a skinning-like relative read: r0 = c[a0.x + base] (+ the address token), the position from it.
Code RelativeProgram(std::uint32_t base, std::initializer_list<Constant> table) {
	Code code{kVs20};
	Writer w{&code, 2};
	Table(&code, table);
	Dcl(w, 0);
	w.Op(kMov, {Dest(st::kTypeTemp, 0), Src(st::kTypeConst, base, true), Src(kAddress, 0)});
	w.Op(kAdd, {Dest(st::kTypeTemp, 1), Src(st::kTypeTemp, 0), Src(kInput, 0)});
	w.Op(kMov, {Dest(st::kTypeRastOut, 0), Src(st::kTypeTemp, 1)});
	code.push_back(st::kEndToken);
	return code;
}

// Runs the instructions the programs above use; a relative read takes a0.x = 0.
struct Machine {
	float r[12][4] = {};
	float c[256][4] = {};
	float v[4][4] = {};
	float position[4] = {};
	bool unknown = false;

	float* Register(std::uint32_t token) {
		const std::uint32_t n = st::RegisterNumber(token);
		switch (st::RegisterType(token)) {
		case st::kTypeTemp: return r[n];
		case kInput: return v[n];
		case st::kTypeConst: return c[n];
		case st::kTypeRastOut: return position;
		default: unknown = true; return r[0];
		}
	}
	void Write(std::uint32_t token, const float value[4]) {
		float* reg = Register(token);
		for (int i = 0; i < 4; ++i) {
			if ((token >> (16 + i) & 1u) != 0) {
				reg[i] = value[i];
			}
		}
	}
	static float Dot4(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]; }
	void Run(const Code& code) {
		const bool ok = st::ForInstructions(code.data(), code.size(), [&](const st::Instruction& in) {
			const std::uint32_t* t = code.data() + in.at;
			float out[4] = {};
			switch (in.opcode) {
			case st::kOpComment: case st::kOpDcl: return;
			case st::kOpDef: std::memcpy(c[st::RegisterNumber(t[1])], t + 2, 4 * sizeof(float)); return;
			case kMov: std::memcpy(out, Register(t[2]), sizeof(out)); break;
			case kAdd: case kMul:
				for (int i = 0; i < 4; ++i) {
					out[i] = in.opcode == kAdd ? Register(t[2])[i] + Register(t[3])[i] : Register(t[2])[i] * Register(t[3])[i];
				}
				break;
			case kMad:
				for (int i = 0; i < 4; ++i) {
					out[i] = Register(t[2])[i] * Register(t[3])[i] + Register(t[4])[i];
				}
				break;
			case kDp4: out[0] = out[1] = out[2] = out[3] = Dot4(Register(t[2]), Register(t[3])); break;
			case kM4x4:
				for (int i = 0; i < 4; ++i) {
					out[i] = Dot4(Register(t[2]), c[st::RegisterNumber(t[3]) + i]);
				}
				break;
			default: unknown = true; return;
			}
			Write(t[1], out);
		});
		unknown = unknown || !ok;
	}
};

void Inputs(Machine* m) {
	const float mvp[4][4] = {{1.3f, 0.01f, -0.2f, 12.5f}, {0.0f, 1.71f, 0.3f, -4.25f}, {0.02f, -0.1f, 1.0001f, 300.7f}, {0.0f, 0.0f, 1.0f, 0.0f}};
	std::memcpy(m->c[0], mvp, sizeof(mvp));
	const float offset[4] = {0.125f, -3.5f, 7.0f, 1.0f};
	std::memcpy(m->c[8], offset, sizeof(offset));
	const float position[4] = {-123.456f, 78.9f, 2048.25f, 1.0f};
	std::memcpy(m->v[0], position, sizeof(position));
	for (int b = 42; b < 96; ++b) {
		for (int i = 0; i < 4; ++i) {
			m->c[b][i] = 0.001f * static_cast<float>(b * 4 + i);
		}
	}
}

// The twin's position against the original's plus the eye register, as bits.
bool TwinAddsEye(const Code& original, const Code& twin, const float (&eye)[4]) {
	Machine a;
	Machine b;
	Inputs(&a);
	Inputs(&b);
	std::memcpy(b.c[kEye], eye, sizeof(eye));
	a.Run(original);
	b.Run(twin);
	float expected[4];
	for (int i = 0; i < 4; ++i) {
		expected[i] = a.position[i] + eye[i];
	}
	return !a.unknown && !b.unknown && std::memcmp(expected, b.position, sizeof(expected)) == 0;
}

// The program with its writes to oPos whose mask meets `masks` written to r5 instead.
Code MovePositionWrites(Code code, std::uint32_t masks) {
	st::ForInstructions(code.data(), code.size(), [&](const st::Instruction& in) {
		const std::uint32_t mask = (code[in.at + 1] >> 16) & 0xFu;
		if (in.opcode != st::kOpComment && in.opcode != st::kOpDcl && in.tokens > 1 && st::IsPosition(code[in.at + 1]) && (mask & masks) != 0) {
			code[in.at + 1] = Dest(st::kTypeTemp, 5, mask);
		}
	});
	return code;
}

std::size_t Instructions(const Code& code) {
	std::size_t n = 0;
	st::ForInstructions(code.data(), code.size(), [&](const st::Instruction& in) { n += in.opcode != st::kOpComment ? 1 : 0; });
	return n;
}

void TestPatchedShapes() {
	Section("The shapes that get a twin, and what the twin computes");
	const float eye[4] = {-0.0815f, 0.0003f, -0.0021f, 0.0f};
	const float zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
	Code twin;
	const Code dp4 = Dp4Program();
	st::Patch p = st::PatchStereoTwin(dp4.data(), dp4.size(), kEye, &twin);
	Check(p.verdict == st::Verdict::kPatched && p.positionWrites == 4 && p.tempRegister == 0 && p.slots == 4 && p.projectionRegister == 0,
	      "vs_2_0, four dp4 straight into oPos: patched, four writes moved to r0 (no temp in use), ModelViewProj at c0");
	Check(twin.size() == dp4.size() + 4 && Instructions(twin) == Instructions(dp4) + 1, "the twin is one add (four tokens) longer");
	Check(twin[twin.size() - 5] == (st::kOpAdd | 3u << 24) && twin[twin.size() - 4] == 0xC00F0000u && twin[twin.size() - 3] == 0x80E40000u &&
	          twin[twin.size() - 2] == (0xA0E40000u | kEye) && twin.back() == st::kEndToken,
	      "add oPos, r0, c96 before the end token, with its length in shader model 2");
	Check(TwinAddsEye(dp4, twin, eye), "the twin's position is the original's plus c96, bit for bit");
	Check(TwinAddsEye(dp4, twin, zero), "with c96 zero the twin's position is the original's");
	const Code sm1 = Sm1Program();
	p = st::PatchStereoTwin(sm1.data(), sm1.size(), kEye, &twin);
	Check(p.verdict == st::Verdict::kPatched && p.positionWrites == 1 && p.tempRegister == 4 && p.slots == 4 + 1 + 1 + 1,
	      "vs_1_1 with a definition, m4x4 and temps up to r3: patched into r4, 7 slots");
	Check(twin[twin.size() - 5] == st::kOpAdd, "shader model 1: the add's opcode token has no length");
	Check(TwinAddsEye(sm1, twin, eye), "vs_1_1: the twin's position is the original's plus c96, bit for bit");
	const Code relative = RelativeProgram(42, {{"Bones", 42, 54}, {"ModelViewProj", 0, 4}});
	p = st::PatchStereoTwin(relative.data(), relative.size(), kEye, &twin);
	Check(p.verdict == st::Verdict::kPatched && p.tempRegister == 2, "a relative read inside the bone palette c42..c95: patched");
	Check(TwinAddsEye(relative, twin, eye), "with the relative read's address token walked over, the twin still adds c96");
	p = st::PatchStereoTwin(dp4.data(), dp4.size(), 200, &twin);
	Check(p.verdict == st::Verdict::kPatched && twin[twin.size() - 2] == (0xA0E40000u | 200u), "another eye register is taken as given");
	Check(st::PatchStereoTwin(dp4.data(), dp4.size(), kEye, nullptr).verdict == st::Verdict::kPatched, "deciding without writing");
}

void TestRefusals() {
	Section("The refusals, one cause each");
	const auto verdict = [](const Code& c) { return st::PatchStereoTwin(c.data(), c.size(), kEye, nullptr).verdict; };
	Code c = Dp4Program();
	c[0] = kPs20;
	Check(verdict(c) == st::Verdict::kNotVertexShader, "a pixel shader");
	Check(st::PatchStereoTwin(nullptr, 0, kEye, nullptr).verdict == st::Verdict::kNotVertexShader, "no byte code");
	Check(verdict(Code{kVs20}) == st::Verdict::kNotVertexShader, "a version token alone");
	c = Dp4Program();
	c[0] = kVs30;
	Check(verdict(c) == st::Verdict::kVersion3, "vs_3_0");
	c = Dp4Program();
	c.pop_back();
	Check(verdict(c) == st::Verdict::kMalformed, "no end token");
	c = Dp4Program();
	c.resize(c.size() - 3);
	c.push_back(st::kEndToken);
	Check(verdict(c) == st::Verdict::kMalformed, "an instruction cut short by the end");
	c = Sm1Program();
	c.insert(c.end() - 1, {kSincos, Dest(st::kTypeTemp, 2), Src(st::kTypeTemp, 0)});
	Check(verdict(c) == st::Verdict::kMalformed, "shader model 1: an opcode vs_1_1 does not have");
	c = Sm1Program();
	c.insert(c.end() - 1, {kMov, Dest(st::kTypeTemp, 2), 0x00E40000u});
	Check(verdict(c) == st::Verdict::kMalformed, "shader model 1: a parameter without bit 31");
	c = Dp4Program();
	c.insert(c.end() - 1, {kCall | 1u << 24, 0xF0000000u | 1u, kRet, kLabel | 1u << 24, 0xF0000000u | 1u, kRet});
	Check(verdict(c) == st::Verdict::kFlowControl, "a call, a label and returns");
	Check(verdict(Dp4Program(kVs20, {{"ModelViewProj", 0, 4}, {"InstanceData", 20, 2}})) == st::Verdict::kInstanced, "the grass's InstanceData");
	Check(verdict(MovePositionWrites(Dp4Program(), 8)) == st::Verdict::kPartialPosition, "oPos.w never written");
	Check(verdict(MovePositionWrites(Dp4Program(), 0xF)) == st::Verdict::kNoPosition, "nothing written to oPos");
	c = Dp4Program();
	Writer w{&c, 2};
	c.pop_back();
	w.Op(kMov, {Dest(st::kTypeTemp, 11), Src(st::kTypeConst, 0)});
	c.push_back(st::kEndToken);
	Check(verdict(c) == st::Verdict::kNoFreeTemp, "r11 in use");
	c.resize(c.size() - 4);
	w.Op(kMov, {Dest(st::kTypeTemp, 10), Src(st::kTypeConst, 0)});
	c.push_back(st::kEndToken);
	Check(st::PatchStereoTwin(c.data(), c.size(), kEye, nullptr).tempRegister == 11 && verdict(c) == st::Verdict::kPatched,
	      "r10 the highest in use: r11 is the twin's");
	c.resize(c.size() - 4);
	w.Op(kMov, {Dest(st::kTypeTemp, 10), Src(st::kTypeConst, kEye)});
	c.push_back(st::kEndToken);
	Check(verdict(c) == st::Verdict::kRegisterTaken, "the program reads c96");
	c = Dp4Program();
	c.pop_back();
	Def(w, kEye, {1.0f, 2.0f, 3.0f, 4.0f});
	c.push_back(st::kEndToken);
	Check(verdict(c) == st::Verdict::kRegisterTaken, "the program defines c96");
	Check(verdict(Dp4Program(kVs20, {{"ModelViewProj", 0, 4}, {"Big", 90, 10}})) == st::Verdict::kRegisterTaken,
	      "the constant table names c90..c99");
	Check(verdict(RelativeProgram(42, {{"ModelViewProj", 0, 4}})) == st::Verdict::kRelativeUnknown, "a relative read in no named array");
}

// vs_1_1 programs of a given slot count: m4x4 into oPos (4) and exp (10 slots in 1.x, 1 in 2.x) and movs.
Code SlotProgram(std::uint32_t version, int exps, int movs) {
	Code code{version};
	Writer w{&code, st::Major(version)};
	Table(&code, {{"ModelViewProj", 0, 4}});
	Dcl(w, 0);
	w.Op(kM4x4, {Dest(st::kTypeRastOut, 0), Src(kInput, 0), Src(st::kTypeConst, 0)});
	for (int i = 0; i < exps; ++i) {
		w.Op(kExp, {Dest(st::kTypeTemp, 1), Src(st::kTypeConst, 0)});
	}
	for (int i = 0; i < movs; ++i) {
		w.Op(kMov, {Dest(st::kTypeTemp, 2), Src(st::kTypeConst, 1)});
	}
	code.push_back(st::kEndToken);
	return code;
}

void TestSlots() {
	Section("The instruction slots: room for the add");
	Code c = SlotProgram(kVs11, 12, 3);
	st::Patch p = st::PatchStereoTwin(c.data(), c.size(), kEye, nullptr);
	Check(p.slots == 127 && p.verdict == st::Verdict::kPatched, "vs_1_1 at 127 slots (12 exp of 10): the add makes 128");
	c = SlotProgram(kVs11, 12, 4);
	p = st::PatchStereoTwin(c.data(), c.size(), kEye, nullptr);
	Check(p.slots == 128 && p.verdict == st::Verdict::kTooLong, "vs_1_1 at 128 slots: too long");
	c = SlotProgram(kVs20, 12, 4);
	p = st::PatchStereoTwin(c.data(), c.size(), kEye, nullptr);
	Check(p.slots == 20 && p.verdict == st::Verdict::kPatched, "the same as vs_2_0: exp is one slot there");
	c = SlotProgram(kVs20, 0, 252);
	Check(st::PatchStereoTwin(c.data(), c.size(), kEye, nullptr).verdict == st::Verdict::kTooLong, "vs_2_0 at 256 slots: too long");
	Check(st::Slots(14, 1) == 10 && st::Slots(15, 1) == 10 && st::Slots(19, 1) == 3 && st::Slots(16, 1) == 1 && st::Slots(16, 2) == 3 &&
	          st::Slots(19, 2) == 1 && st::Slots(20, 1) == 4 && st::Slots(23, 2) == 3 && st::Slots(24, 2) == 2 && st::Slots(37, 2) == 8 &&
	          st::Slots(st::kOpDcl, 1) == 0 && st::Slots(st::kOpDef, 2) == 0 && st::Slots(kLabel, 2) == 0 && st::Slots(kAdd, 1) == 1,
	      "the tables: exp / log 10 and frc 3 in 1.x, lit 3 in 2.x, the matrix forms, sincos 8, declarations none");
}

void TestConstantTable() {
	Section("The constant table as read");
	Code c{kVs20};
	Table(&c, {{"Bones", 42, 54}, {"InstanceData", 20, 2}});
	st::ConstantTable t = st::ReadConstantTable(c.data() + 2, c.size() - 2);
	Check(t.found && t.instanceData && t.ranges == 2 && t.RangeOf(95) == 0 && t.RangeOf(96) == st::ConstantTable::kMaxRanges && t.RangeOf(21) == 1,
	      "two ranges, the bone palette ends before c96, InstanceData seen");
	Check(t.projection == -1, "no ModelViewProj named: no projection register");
	const auto projection = [](std::initializer_list<Constant> constants) {
		Code code{kVs20};
		Table(&code, constants);
		return st::ReadConstantTable(code.data() + 2, code.size() - 2).projection;
	};
	Check(projection({{"Bones", 42, 54}, {"SkinModelViewProj", 1, 4}}) == 1 && projection({{"WorldViewProj", 0, 4}}) == 0 &&
	          projection({{"ModelViewProj", 9, 4}, {"SkinModelViewProj", 1, 4}}) == 9,
	      "SkinModelViewProj, WorldViewProj, and the first one named");
	Check(projection({{"ModelViewProj", 0, 3}}) == -1 && projection({{"ModelViewProjX", 0, 4}}) == -1 && projection({{"ModelView", 0, 4}}) == -1,
	      "three registers, a longer or a shorter name: none");
	Code bad = c;
	const std::uint32_t far = 0x10000;
	std::memcpy(reinterpret_cast<unsigned char*>(bad.data() + 2) + 4 + 28, &far, 4);
	Check(!st::ReadConstantTable(bad.data() + 2, bad.size() - 2).found, "a name offset outside the comment: no table");
	Check(!st::ReadConstantTable(c.data() + 2, 4).found, "a comment too short for the header: no table");
	Code other = c;
	std::memcpy(other.data() + 2, "XTAB", 4);
	Check(!st::ReadConstantTable(other.data() + 2, other.size() - 2).found, "another comment: no table");
}

}  // namespace

void TestClone() {
	Section("The clone mode's copy: the same instructions with a comment, a program of its own");
	int wrong = 0;
	for (const Code& program : {Dp4Program(), Sm1Program(), RelativeProgram(42, {{"Bones", 42, 54}, {"ModelViewProj", 0, 4}})}) {
		Code copy;
		const bool cloned = st::CloneProgram(program.data(), program.size(), &copy);
		const std::size_t n = program.size();
		const bool shape = cloned && copy.size() == n + 2 && std::memcmp(copy.data(), program.data(), (n - 1) * sizeof(std::uint32_t)) == 0 &&
		                   copy[n - 1] == (st::kOpComment | 1u << 16) && copy[n] == st::kCloneMarker && copy.back() == st::kEndToken;
		Machine a;
		Machine b;
		Inputs(&a);
		Inputs(&b);
		a.Run(program);
		b.Run(copy);
		const bool same = !a.unknown && !b.unknown && std::memcmp(a.position, b.position, sizeof(a.position)) == 0;
		const st::Patch p = st::PatchStereoTwin(program.data(), n, kEye, nullptr);
		const st::Patch q = cloned ? st::PatchStereoTwin(copy.data(), copy.size(), kEye, nullptr) : st::Patch{};
		const bool scansSame = q.verdict == p.verdict && q.positionWrites == p.positionWrites && q.slots == p.slots && q.tempRegister == p.tempRegister;
		wrong += shape && same && scansSame ? 0 : 1;
	}
	Check(wrong == 0, "vs_2_0, vs_1_1 and a relative read: the tokens up to the end, the comment \"OBNG\", the end; the same position bits; the same scan");
	Code copy;
	Check(!st::CloneProgram(nullptr, 0, &copy), "no byte code: no copy");
	const std::uint32_t pixel[] = {0xFFFF0200u, st::kEndToken};
	Check(!st::CloneProgram(pixel, 2, &copy), "a pixel shader: no copy");
	Code cut = Dp4Program();
	cut.pop_back();
	Check(!st::CloneProgram(cut.data(), cut.size(), &copy), "no end token: no copy");
	const std::uint32_t empty[] = {0xFFFE0200u, st::kEndToken};
	Check(st::CloneProgram(empty, 2, &copy) && copy.size() == 4 && copy[0] == 0xFFFE0200u && copy[1] == (st::kOpComment | 1u << 16),
	      "no instruction at all: the version, the comment, the end");
}

int main() {
	TestPatchedShapes();
	TestClone();
	TestRefusals();
	TestSlots();
	TestConstantTable();
	return Failures();
}
