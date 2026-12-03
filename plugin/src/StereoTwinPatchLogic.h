#pragma once

// The second eye's twin of a vertex program ([Route] StereoTwin, stage 1 of
// artifacts/audit/one-draw-stereo.md), free of the engine and of Direct3D
// (plugin/tests/StereoTwinPatchLogicTest.cpp, StereoTwinPatchPackageTest.cpp).
//
// Today the second eye's draw moves the camera, re-applies the view's
// constants and carries registers (StereoEyeSwitchLogic.h, 0.42 - 0.44 us a
// switch, about 1 150 a frame - docs/decomp-audit-2026-12-03.md block 3).
// The twin is the same program with its clip position moved by one constant
// register, so the second eye's draw needs that register, the twin and a
// viewport:
//
//     ... the program, every write to oPos written to rT instead ...
//     add oPos, rT, cEye          ; appended before the end token
//
// Why one add is enough (derived): the eye switch changes only the view's
// translation row (ShiftedRows), so ModelViewProj = W x V x P changes only
// in its translation row, by D = dt x P (dt the view-space shift, P the
// projection), and a point's clip position (w = 1 after the world
// transform) moves by exactly D. cEye holds D for the second eye
// (StereoTwinLogic.h). The twin's position differs from the re-applied
// program's by rounding only, which makes it class C; the first eye keeps
// the original program and is untouched.
//
// What a program must be to get a twin, so no list of the game's programs
// is needed: a vertex shader of version 1.x or 2.x (3.0 names its position
// output by dcl_position and is not handled), no flow control, every
// component of oPos written, a temp register left over, no read, definition
// or constant-table entry of the eye register, every relative read inside an
// array the constant table names that does not reach the eye register, not
// the grass's instanced program (the engine uploads its InstanceData far
// beyond its table - c245 measured, GrassFadePatchLogic.h), and room for
// one more instruction slot (128 in 1.x, 256 in 2.x).
//
// The byte code as read here (d3d9types.h "Direct3D Shader Codes", and the
// instruction slot tables of learn.microsoft.com "Instructions - vs_1_1" /
// "Instructions - vs_2_0"): in shader model 1 the opcode token carries no
// length, each opcode has a fixed number of parameter tokens (the table
// below), a relative source has no extra token; from 2.0 bits 24..27 of the
// opcode token count the tokens that follow. A comment is opcode 0xFFFE with
// its length in bits 16..30. Register tokens: bit 31 set, the number in bits
// 0..10, the type in bits 28..30 and 11..12, a destination's write mask in
// bits 16..19, relative addressing bit 13.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "GrassFadePatchLogic.h"

namespace obng::plugin::stereo_twin {

using grass_fade::kEndToken;
using grass_fade::kOpcodeMask;
using grass_fade::kOpComment;
using grass_fade::kTypeConst;
using grass_fade::kTypeRastOut;
using grass_fade::kTypeTemp;
using grass_fade::RegisterNumber;
using grass_fade::RegisterType;

constexpr std::uint32_t kOpAdd = 2;
constexpr std::uint32_t kOpDcl = 31;
constexpr std::uint32_t kOpDefB = 47;
constexpr std::uint32_t kOpDefI = 48;
constexpr std::uint32_t kOpDef = 81;
constexpr std::uint32_t kTempRegisters = 12;    // vs_1_1 and vs_2_0: r0..r11
constexpr std::uint32_t kRelativeBit = 1u << 13;
constexpr std::uint32_t kPositionMaskShift = 16;
constexpr std::uint32_t kDefaultEyeRegister = 96;  // the first above the bone palettes (c42..c95 in package 004)

constexpr std::uint32_t Major(std::uint32_t versionToken) {
	return (versionToken >> 8) & 0xFFu;
}

constexpr bool IsVertexShader(std::uint32_t versionToken) {
	return (versionToken & 0xFFFF0000u) == 0xFFFE0000u;
}

// The parameter tokens of a shader model 1 vertex instruction; -1 for an
// opcode vs_1_1 does not have.
constexpr int Sm1Parameters(std::uint32_t opcode) {
	switch (opcode) {
	case 0: return 0;                                         // nop
	case 1: case 6: case 7: case 14: case 15: case 16:        // mov rcp rsq exp log lit
	case 19: case 78: case 79: return 2;                      // frc expp logp
	case 2: case 3: case 5: case 8: case 9: case 10: case 11:  // add sub mul dp3 dp4 min max
	case 12: case 13: case 17: return 3;                      // slt sge dst
	case 20: case 21: case 22: case 23: case 24: return 3;    // m4x4 m4x3 m3x4 m3x3 m3x2
	case 4: return 4;                                         // mad
	case kOpDcl: return 2;                                    // usage, register
	case kOpDef: return 5;                                    // register, four floats
	default: return -1;
	}
}

// Instruction slots (the two tables named above); 0 for what takes none.
constexpr std::uint32_t Slots(std::uint32_t opcode, std::uint32_t major) {
	switch (opcode) {
	case kOpDcl: case kOpDef: case kOpDefI: case kOpDefB: case 30: return 0;  // label
	case 20: case 22: return 4;                                               // m4x4 m3x4
	case 21: case 23: return 3;                                               // m4x3 m3x3
	case 24: case 33: case 18: case 25: case 29: case 39: return 2;           // m3x2 crs lrp call endloop endrep
	case 14: case 15: return major < 2 ? 10u : 1u;                            // exp log
	case 19: return major < 2 ? 3u : 1u;                                      // frc
	case 16: return major < 2 ? 1u : 3u;                                      // lit
	case 26: case 27: case 32: case 34: case 36: case 38: case 40: return 3;  // callnz loop pow sgn nrm rep if
	case 37: return 8;                                                        // sincos
	default: return 1;
	}
}

constexpr std::uint32_t SlotLimit(std::uint32_t major) {
	return major < 2 ? 128u : 256u;
}

constexpr bool IsFlowControl(std::uint32_t opcode) {
	return (opcode >= 25 && opcode <= 30) || (opcode >= 38 && opcode <= 45);
}

struct Instruction {
	std::size_t at = 0;      // index of the opcode token
	std::size_t tokens = 0;  // the opcode token and its parameters
	std::uint32_t opcode = 0;
};

// Walks the instructions, comments included, the end token excluded; false
// when the byte code ends inside one, has no end token, holds an opcode
// shader model 1 does not know, or a shader model 1 parameter without bit 31
// (a definition's floats excepted).
template <class Visit>
bool ForInstructions(const std::uint32_t* code, std::size_t count, Visit&& visit) {
	const std::uint32_t major = Major(code[0]);
	std::size_t i = 1;
	while (i < count) {
		const std::uint32_t token = code[i];
		if (token == kEndToken) {
			return true;
		}
		Instruction in;
		in.at = i;
		in.opcode = token & kOpcodeMask;
		if (in.opcode == kOpComment) {
			in.tokens = 1 + ((token >> 16) & 0x7FFFu);
		} else if (major >= 2) {
			in.tokens = 1 + ((token >> 24) & 0xFu);
		} else {
			const int parameters = Sm1Parameters(in.opcode);
			if (parameters < 0) {
				return false;
			}
			in.tokens = 1 + static_cast<std::size_t>(parameters);
		}
		if (in.tokens > count - i) {
			return false;
		}
		if (major < 2 && in.opcode != kOpComment) {
			const std::size_t registers = in.opcode == kOpDef ? 1 : in.tokens - 1;
			for (std::size_t k = 1; k <= registers; ++k) {
				if ((code[i + k] & 0x80000000u) == 0) {
					return false;
				}
			}
		}
		visit(in);
		i += in.tokens;
	}
	return false;
}

// The float registers a constant table names, and whether it names the
// grass's InstanceData. Anything out of the comment's bounds is no table.
struct ConstantTable {
	static constexpr std::size_t kMaxRanges = 64;
	bool found = false;
	bool instanceData = false;
	int projection = -1;  // the first register of ModelViewProj / SkinModelViewProj / WorldViewProj (four), -1 none
	std::size_t ranges = 0;
	std::uint16_t first[kMaxRanges] = {};
	std::uint16_t count[kMaxRanges] = {};

	// The index of the range that holds register r, or kMaxRanges.
	std::size_t RangeOf(std::uint32_t r) const {
		for (std::size_t i = 0; i < ranges; ++i) {
			if (r >= first[i] && r < static_cast<std::uint32_t>(first[i]) + count[i]) {
				return i;
			}
		}
		return kMaxRanges;
	}
};

inline ConstantTable ReadConstantTable(const std::uint32_t* words, std::size_t wordCount) {
	ConstantTable table;
	const auto* bytes = reinterpret_cast<const unsigned char*>(words);
	const std::size_t size = wordCount * sizeof(std::uint32_t);
	if (size < 4 + 28 || std::memcmp(bytes, "CTAB", 4) != 0) {
		return table;
	}
	const unsigned char* base = bytes + 4;
	const std::size_t room = size - 4;
	std::uint32_t head[7];
	std::memcpy(head, base, sizeof(head));
	const std::uint32_t constants = head[3];
	const std::uint32_t info = head[4];
	if (info > room || constants > (room - info) / grass_fade::kConstantInfoBytes || constants > ConstantTable::kMaxRanges) {
		return table;
	}
	for (std::uint32_t i = 0; i < constants; ++i) {
		const unsigned char* record = base + info + i * grass_fade::kConstantInfoBytes;
		std::uint32_t nameOffset = 0;
		std::uint16_t fields[3];
		std::memcpy(&nameOffset, record, sizeof(nameOffset));
		std::memcpy(fields, record + 4, sizeof(fields));
		if (nameOffset >= room) {
			return ConstantTable{};
		}
		if (fields[0] != grass_fade::kRegisterSetFloat) {
			continue;
		}
		const char* name = reinterpret_cast<const char*>(base + nameOffset);
		const auto is = [name, most = room - nameOffset](const char* word) {
			const std::size_t n = std::strlen(word) + 1;  // with the terminator: the whole name
			return n <= most && std::memcmp(name, word, n) == 0;
		};
		table.instanceData = table.instanceData || is("InstanceData");
		if (fields[2] == 4 && table.projection < 0 && (is("ModelViewProj") || is("SkinModelViewProj") || is("WorldViewProj"))) {
			table.projection = fields[1];
		}
		table.first[table.ranges] = fields[1];
		table.count[table.ranges] = fields[2];
		++table.ranges;
	}
	table.found = true;
	return table;
}

enum class Verdict : std::uint8_t {
	kPatched,
	kNotVertexShader,  // not a vertex shader, or no byte code
	kVersion3,         // vs_3_0: the position is an output register named by dcl_position
	kMalformed,        // the walk failed (see ForInstructions)
	kFlowControl,      // a call, label, loop, repeat or branch
	kNoPosition,       // nothing writes oPos
	kPartialPosition,  // the writes to oPos leave a component out
	kNoFreeTemp,       // r11 is in use
	kRegisterTaken,    // the eye register is read, defined or named by the constant table
	kRelativeUnknown,  // a relative read whose array the table does not name
	kInstanced,        // InstanceData (the grass's, distant LOD's): the instance uploads reach far beyond the table
	kTooLong,          // no room for one more instruction slot
};
constexpr std::size_t kVerdicts = static_cast<std::size_t>(Verdict::kTooLong) + 1;

constexpr const char* VerdictName(Verdict v) {
	switch (v) {
	case Verdict::kPatched: return "patched";
	case Verdict::kNotVertexShader: return "not a vertex shader";
	case Verdict::kVersion3: return "a vs_3_0 program";
	case Verdict::kMalformed: return "byte code that does not walk";
	case Verdict::kFlowControl: return "flow control";
	case Verdict::kNoPosition: return "no write to oPos";
	case Verdict::kPartialPosition: return "oPos not written whole";
	case Verdict::kNoFreeTemp: return "no free temp register";
	case Verdict::kRegisterTaken: return "the eye register in use";
	case Verdict::kRelativeUnknown: return "a relative read outside the named arrays";
	case Verdict::kInstanced: return "a program with InstanceData";
	default: return "no room for one more instruction";
	}
}

// What one walk over a program finds.
struct Scan {
	bool whole = false;
	bool flowControl = false;
	bool eyeTaken = false;        // read or defined by an instruction
	bool relativeUnknown = false;
	ConstantTable table;
	std::uint32_t positionMask = 0;  // the union of the write masks to oPos
	std::size_t positionWrites = 0;
	std::uint32_t highestTemp = 0;
	bool anyTemp = false;
	std::uint32_t slots = 0;
	std::vector<std::size_t> relativeReads;  // token indices of relative constant sources, checked after the walk
};

inline bool IsPosition(std::uint32_t token) {
	return RegisterType(token) == kTypeRastOut && RegisterNumber(token) == 0;
}

inline Scan ScanProgram(const std::uint32_t* code, std::size_t count, std::uint32_t eyeRegister) {
	Scan s;
	const std::uint32_t major = Major(code[0]);
	s.whole = ForInstructions(code, count, [&](const Instruction& in) {
		if (in.opcode == kOpComment) {
			if (!s.table.found) {
				s.table = ReadConstantTable(code + in.at + 1, in.tokens - 1);
			}
			return;
		}
		s.slots += Slots(in.opcode, major);
		s.flowControl = s.flowControl || IsFlowControl(in.opcode);
		const bool definition = in.opcode == kOpDef || in.opcode == kOpDefI || in.opcode == kOpDefB;
		const std::size_t first = in.at + (in.opcode == kOpDcl ? 2 : 1);
		const std::size_t end = definition ? in.at + 2 : in.at + in.tokens;
		for (std::size_t i = first; i < end; ++i) {
			const std::uint32_t token = code[i];
			const std::uint32_t type = RegisterType(token);
			if (type == kTypeTemp) {
				s.anyTemp = true;
				s.highestTemp = RegisterNumber(token) > s.highestTemp ? RegisterNumber(token) : s.highestTemp;
			}
			if (type == kTypeConst && RegisterNumber(token) == eyeRegister) {
				s.eyeTaken = true;
			}
			const bool destination = i == in.at + 1 && in.opcode != kOpDcl;
			if (destination && IsPosition(token)) {
				s.positionMask |= (token >> kPositionMaskShift) & 0xFu;
				++s.positionWrites;
			}
			if (!destination && type == kTypeConst && (token & kRelativeBit) != 0) {
				s.relativeReads.push_back(i);
			}
			if (major >= 2 && !destination && (token & kRelativeBit) != 0) {
				++i;  // shader model 2: the address register's token follows a relative source
			}
		}
	});
	return s;
}

// Every relative read must lie in an array the table names (a dynamic index
// stays in its array; an array that holds the eye register is refused
// before this, as kRegisterTaken).
inline bool RelativeReadsNamed(const std::uint32_t* code, const Scan& s) {
	for (const std::size_t i : s.relativeReads) {
		if (s.table.RangeOf(RegisterNumber(code[i])) == ConstantTable::kMaxRanges) {
			return false;
		}
	}
	return true;
}

inline Verdict Decide(const std::uint32_t* code, const Scan& s, std::uint32_t eyeRegister) {
	if (!s.whole) {
		return Verdict::kMalformed;
	}
	if (s.flowControl) {
		return Verdict::kFlowControl;
	}
	if (s.table.instanceData) {
		return Verdict::kInstanced;
	}
	if (s.positionWrites == 0) {
		return Verdict::kNoPosition;
	}
	if (s.positionMask != 0xFu) {
		return Verdict::kPartialPosition;
	}
	if (s.anyTemp && s.highestTemp + 1 >= kTempRegisters) {
		return Verdict::kNoFreeTemp;
	}
	if (s.eyeTaken || s.table.RangeOf(eyeRegister) != ConstantTable::kMaxRanges) {
		return Verdict::kRegisterTaken;
	}
	if (!RelativeReadsNamed(code, s)) {
		return Verdict::kRelativeUnknown;
	}
	if (s.slots + 1 > SlotLimit(Major(code[0]))) {
		return Verdict::kTooLong;
	}
	return Verdict::kPatched;
}

struct Patch {
	Verdict verdict = Verdict::kNotVertexShader;
	std::uint32_t tempRegister = 0;  // rT, where the position goes before the add
	std::uint32_t eyeRegister = 0;
	std::size_t positionWrites = 0;  // destinations moved from oPos to rT
	std::uint32_t slots = 0;         // the original's instruction slots
	int projectionRegister = -1;     // ConstantTable::projection
};

// The twin's tokens: the original with its writes to oPos moved to rT, and
// "add oPos, rT, cEye" before the end token.
inline void WriteTwin(const std::uint32_t* code, std::size_t count, const Patch& patch, std::vector<std::uint32_t>* out) {
	out->assign(code, code + count);
	const std::uint32_t major = Major(code[0]);
	std::size_t end = 0;
	ForInstructions(code, count, [&](const Instruction& in) {
		end = in.at + in.tokens;
		if (in.opcode == kOpComment || in.opcode == kOpDcl || in.tokens < 2 || !IsPosition(code[in.at + 1])) {
			return;
		}
		const std::uint32_t kept = code[in.at + 1] & ~(0x7FFu | (0x3u << 11) | (0x7u << 28));
		(*out)[in.at + 1] = kept | patch.tempRegister;  // the type bits zero: a temp
	});
	const std::uint32_t add[] = {
	    kOpAdd | (major >= 2 ? 3u << 24 : 0u),
	    0x80000000u | (0xFu << 16) | (kTypeRastOut << 28),            // oPos, all four components
	    0x80000000u | (grass_fade::kSwizzleXyzw << 16) | patch.tempRegister,  // rT
	    0x80000000u | (kTypeConst << 28) | (grass_fade::kSwizzleXyzw << 16) | patch.eyeRegister,  // cEye
	};
	out->resize(end);
	out->insert(out->end(), add, add + 4);
	out->push_back(kEndToken);
}

// The clone mode's copy of a program ([Route] StereoTwin=3): the same tokens
// with a comment of one dword ("OBNG") before the end token. A device keys a
// program by its bytes - DXVK by an MD5 of the byte code up to its end token
// (src/d3d9/d3d9_device.cpp CreateShaderModule, read on master 2026-12-03) -
// so the copy is a program of its own with the same instructions: binding it
// costs what a change of program costs and changes nothing on screen.
constexpr std::uint32_t kCloneMarker = 0x474E424Fu;  // "OBNG"

inline bool CloneProgram(const std::uint32_t* code, std::size_t count, std::vector<std::uint32_t>* out) {
	if (code == nullptr || count < 2 || !IsVertexShader(code[0])) {
		return false;
	}
	std::size_t end = 1;
	if (!ForInstructions(code, count, [&end](const Instruction& in) { end = in.at + in.tokens; })) {
		return false;
	}
	out->assign(code, code + end);
	out->push_back(kOpComment | (1u << 16));
	out->push_back(kCloneMarker);
	out->push_back(kEndToken);
	return true;
}

// Decides and, for kPatched, writes the twin into *out (null: decide only).
inline Patch PatchStereoTwin(const std::uint32_t* code, std::size_t count, std::uint32_t eyeRegister, std::vector<std::uint32_t>* out) {
	Patch patch;
	patch.eyeRegister = eyeRegister;
	if (code == nullptr || count < 2 || !IsVertexShader(code[0])) {
		patch.verdict = Verdict::kNotVertexShader;
		return patch;
	}
	if (Major(code[0]) >= 3) {
		patch.verdict = Verdict::kVersion3;
		return patch;
	}
	const Scan s = ScanProgram(code, count, eyeRegister);
	patch.verdict = Decide(code, s, eyeRegister);
	patch.positionWrites = s.positionWrites;
	patch.slots = s.slots;
	patch.projectionRegister = s.table.projection;
	patch.tempRegister = s.anyTemp ? s.highestTemp + 1 : 0;
	if (patch.verdict == Verdict::kPatched && out != nullptr) {
		WriteTwin(code, count, patch, out);
	}
	return patch;
}

}  // namespace obng::plugin::stereo_twin
