#pragma once
// The Direct3D 9 side of [Route] DrawInstancing (DrawInstancing.h): what the
// device holds for a draw (mode 1's comparison), whether its programs are
// SLS2003's, the instance buffer and the instanced draw itself with
// everything it changes put back. Render thread only. The device is a
// std::uint32_t handle; the COM calls go through d3d9.h's interfaces.
#include <cstdint>

#include "DrawInstancingLogic.h"
#include "Lighting30InstancingLogic.h"
#include "ShadowTimeInfo.h"

namespace obng::plugin::draw_instancing {

// One indexed device draw as the whole draw makes it (d3d9.h
// DrawIndexedPrimitive's arguments).
struct IndexedCall {
	std::uint32_t type = 0;
	std::int32_t base = 0;
	std::uint32_t minIndex = 0;
	std::uint32_t vertices = 0;
	std::uint32_t start = 0;
	std::uint32_t count = 0;
};

// What mode 1 compares between a group's records: the vertex registers
// c0..c33, the pixel registers c1, c2, c7, the textures of stages 0, 1, 6, 7
// and the programs and declaration (as identities: the references are
// released at once).
struct DeviceState {
	float vs[kVertexRegisters][4];
	float ps[3][4];
	std::uint32_t textures[4];
	std::uint32_t vertexShader;
	std::uint32_t pixelShader;
	std::uint32_t declaration;
};

// A group's leader drawn instanced.
struct Emission {
	bool on = false;
	std::uint32_t geometry = 0;
	std::uint32_t passObject = 0;
	ProgramKind kind = ProgramKind::kNone;
	InstanceRows rows{};  // the leader's
	std::uint32_t first = 0;
	std::uint32_t count = 0;
	bool checked = false;
	bool used = false;
	bool failed = false;
	Fallback why = Fallback::kNotDrawn;
};

// Mode 1: the record whose device state is read at its first device draw.
struct Verifying {
	bool on = false;
	bool leader = false;
	bool done = false;
	bool haveLeader = false;
	std::uint32_t geometry = 0;
	std::uint32_t record = 0;
	std::uint32_t pass = 0;
	ProgramKind kind = ProgramKind::kNone;
	OnePassState onePassLeader{};
	InstanceRows leaderRows{};
	float leaderScale = 0.0f;
	InstanceRows rows{};
	Derived derived{};
	DeviceState leaderState{};
};

bool ReadDeviceState(std::uint32_t device, DeviceState* out);

// The device's vertex registers c0..c33.
bool ReadVertexRegisters(std::uint32_t device, float (&out)[kVertexRegisters][4]);

// The kind of the device's current programs: SLS2003 when the vertex and
// pixel program are SLS2003.vso (996 bytes, FNV-1a 55A67685) and the
// SLS2003.pso the instanced pixel program was translated from (864 bytes,
// C39FE354); the one pass's when the vertex program is SM3000.vso or
// SM3002.vso (Lighting30InstancingLogic.h) and the device is DXVK's - only it
// instances a vs_2_0 program (DeviceIsDxvk); none otherwise. Cached per
// program object.
ProgramKind ProgramKindOf(std::uint32_t device);

// Whether the device answers DXVK's interop interface ID3D9VkInteropDevice
// (2eaa4b89-0107-4bdb-87f7-0f541c493ce0, DXVK's d3d9 interop header and OBVR's
// render/GameDevice.cpp); asked once per device.
bool DeviceIsDxvk(std::uint32_t device);

// The device's current vertex program's bytecode size and FNV-1a (0, 0 when none or unreadable): the learning
// line's look at what a record that was not predicted drew with.
void DescribeVertexProgram(std::uint32_t device, std::uint32_t* size, std::uint32_t* hash);

// Mode 1 of the one pass: the registers its programs read, the maps of
// stages 0 and 1, the programs and the declaration.
bool ReadOnePassState(std::uint32_t device, OnePassState* out);

// The instance rows written into the instance buffer in one lock; the index
// of the first in *first. False when there is no room or the buffer cannot
// be made or locked.
bool WriteInstances(std::uint32_t device, const InstanceData* rows, std::uint32_t count, std::uint32_t* first);

// The draw `call` for `count` instances from `first` on: OBNG's programs, the
// device's declaration with the instance stream added, the derived constants
// and the shadow rows' form (c34.x: 1 each copy's own world rows, 0 the
// derived rows); afterwards the programs, the declaration, the streams and
// c0..c34 (given in `registers`) as they were. False (with the reason) when
// nothing was drawn.
bool DrawInstanced(std::uint32_t device, const Derived& derived, const float (&registers)[kVertexRegisters][4], float shadowMode, std::uint32_t first,
                   std::uint32_t count, const IndexedCall& call, Fallback* why);

// The one pass's instanced draw: the device's declaration with the instance
// stream added, OBNG's vertex program of that kind in place of the game's
// (Lighting30Instanced.hlsl), the game's pixel program and every constant as
// the leader's draw left them; afterwards the declaration, the vertex program
// and the streams as they were. False (with the reason) when nothing was drawn.
bool DrawInstancedOnePass(std::uint32_t device, ProgramKind kind, std::uint32_t first, std::uint32_t count, const IndexedCall& call, Fallback* why);

// Hooks the device's Reset once (its vtable slot 16), so that the instance
// buffer - the one default-pool object - is released before the engine's
// Reset runs and made anew afterwards.
void EnsureDeviceResetHook(std::uint32_t device, LogFn log);

}  // namespace obng::plugin::draw_instancing
