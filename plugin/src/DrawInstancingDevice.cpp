#include "DrawInstancingDevice.h"

#include <windows.h>

#include <d3d9.h>

#include <cstring>

#include "Memory.h"
#include "ProgramKindMemoLogic.h"
#include "StereoTwin.h"
#include "shaders/Lighting30InstancedBytecode.h"
#include "shaders/SLS2003InstancedBytecode.h"

namespace obng::plugin::draw_instancing {

namespace {

IDirect3DDevice9* AsDevice(std::uint32_t device) {
	return reinterpret_cast<IDirect3DDevice9*>(static_cast<std::uintptr_t>(device));
}

std::uint32_t Identity(const void* object) {
	return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(object));
}

template <class T>
void ReleaseIf(T* object) {
	if (object != nullptr) {
		object->Release();
	}
}

// ---- Which programs are SLS2003's or the one pass's ---------------------------------

constexpr std::uint32_t kSlsVertexSize = 996;
constexpr std::uint32_t kSlsVertexHash = 0x55A67685u;
constexpr std::uint32_t kSlsPixelSize = 864;
constexpr std::uint32_t kSlsPixelHash = 0xC39FE354u;

std::uint32_t Fnv(const std::uint8_t* bytes, std::uint32_t count) {
	std::uint32_t h = 2166136261u;
	for (std::uint32_t i = 0; i < count; ++i) {
		h ^= bytes[i];
		h *= 16777619u;
	}
	return h;
}

// A program object's bytecode size and FNV-1a; false when it cannot be read
// or is larger than the programs looked for.
template <class Shader>
bool CodeKey(Shader* shader, std::uint32_t* size, std::uint32_t* hash) {
	UINT have = 0;
	std::uint8_t code[1024];
	if (shader == nullptr || FAILED(shader->GetFunction(nullptr, &have)) || have == 0 || have > sizeof(code) || FAILED(shader->GetFunction(code, &have))) {
		return false;
	}
	*size = have;
	*hash = Fnv(code, have);
	return true;
}

// The kind a vertex program stands for: SLS2003's (its pixel program checked
// apart), the one pass's two, none. A pixel program: SLS2003's or none.
template <class Shader>
std::uint8_t KindOfVertex(Shader* shader) {
	std::uint32_t size = 0, hash = 0;
	if (!CodeKey(shader, &size, &hash)) {
		return 0;
	}
	return size == kSlsVertexSize && hash == kSlsVertexHash ? static_cast<std::uint8_t>(ProgramKind::kSls2003) : static_cast<std::uint8_t>(OnePassKindOf(size, hash));
}

template <class Shader>
std::uint8_t KindOfPixel(Shader* shader) {
	std::uint32_t size = 0, hash = 0;
	return CodeKey(shader, &size, &hash) && size == kSlsPixelSize && hash == kSlsPixelHash ? static_cast<std::uint8_t>(ProgramKind::kSls2003) : 0;
}

// Program objects seen, by identity: the kind each one is
// (ProgramKindMemoLogic.h; a stereo twin by its original's code).
ProgramMemo g_vertexMemo[kProgramMemos];
ProgramMemo g_pixelMemo[kProgramMemos];

IDirect3DVertexShader9* AsVertexShader(std::uint32_t object) {
	return reinterpret_cast<IDirect3DVertexShader9*>(static_cast<std::uintptr_t>(object));
}

IDirect3DPixelShader9* AsPixelShader(std::uint32_t object) {
	return reinterpret_cast<IDirect3DPixelShader9*>(static_cast<std::uintptr_t>(object));
}

std::uint32_t Itself(std::uint32_t object) {
	return object;
}

// The bound vertex program as the engine bound it: a stereo twin's original.
std::uint32_t EngineProgram(IDirect3DVertexShader9* bound) {
	return StereoTwinOriginalOf(Identity(bound));
}

// ---- OBNG's own objects ----------------------------------------------------------

constexpr std::uint32_t kInstanceStride = sizeof(InstanceData);  // four float4
constexpr std::uint32_t kInstanceCapacity = 16384;

IDirect3DDevice9* g_device = nullptr;
IDirect3DVertexShader9* g_vertexShader = nullptr;
IDirect3DPixelShader9* g_pixelShader = nullptr;
bool g_programsFailed = false;
IDirect3DVertexShader9* g_onePassPlain = nullptr;   // Lighting30Instanced.hlsl VS
IDirect3DVertexShader9* g_onePassColour = nullptr;  // VSColour
IDirect3DVertexShader9* g_onePassShadow = nullptr;        // VSShadow
IDirect3DVertexShader9* g_onePassShadowColour = nullptr;  // VSShadowColour
bool g_onePassFailed = false;
IDirect3DVertexBuffer9* g_instances = nullptr;
std::uint32_t g_instanceNext = 0;

// The engine's declarations with the instance stream added, by the engine's
// declaration (a reference held, so that its address cannot come back as
// another one).
struct Declaration {
	IDirect3DVertexDeclaration9* original = nullptr;
	IDirect3DVertexDeclaration9* instanced = nullptr;
	std::uint32_t streams = 0;        // the original's streams, a bit each
	std::uint32_t instanceStream = 0;
};
constexpr std::uint32_t kDeclarations = 64;
Declaration g_declarations[kDeclarations];
std::uint32_t g_declarationCount = 0;

void ReleaseAll() {
	ReleaseIf(g_instances);
	g_instances = nullptr;
	g_instanceNext = 0;
	ReleaseIf(g_vertexShader);
	ReleaseIf(g_pixelShader);
	g_vertexShader = nullptr;
	g_pixelShader = nullptr;
	g_programsFailed = false;
	ReleaseIf(g_onePassPlain);
	ReleaseIf(g_onePassColour);
	ReleaseIf(g_onePassShadow);
	ReleaseIf(g_onePassShadowColour);
	g_onePassPlain = nullptr;
	g_onePassColour = nullptr;
	g_onePassShadow = nullptr;
	g_onePassShadowColour = nullptr;
	g_onePassFailed = false;
	for (std::uint32_t i = 0; i < g_declarationCount; ++i) {
		ReleaseIf(g_declarations[i].instanced);
		ReleaseIf(g_declarations[i].original);
	}
	g_declarationCount = 0;
}

// The objects belong to one device; another device starts them anew.
bool EnsurePrograms(IDirect3DDevice9* device) {
	if (device != g_device) {
		ReleaseAll();
		g_device = device;
	}
	if (g_vertexShader != nullptr && g_pixelShader != nullptr) {
		return true;
	}
	if (g_programsFailed) {
		return false;
	}
	if (FAILED(device->CreateVertexShader(reinterpret_cast<const DWORD*>(shaders::kSLS2003InstancedVertex), &g_vertexShader)) ||
	    FAILED(device->CreatePixelShader(reinterpret_cast<const DWORD*>(shaders::kSLS2003InstancedPixel), &g_pixelShader))) {
		ReleaseIf(g_vertexShader);
		ReleaseIf(g_pixelShader);
		g_vertexShader = nullptr;
		g_pixelShader = nullptr;
		g_programsFailed = true;
		return false;
	}
	return true;
}

// The one pass's four instanced vertex programs, made with the SLS2003 pair's
// device (EnsurePrograms first).
bool EnsureOnePassPrograms(IDirect3DDevice9* device) {
	if (!EnsurePrograms(device)) {
		return false;
	}
	if (g_onePassPlain != nullptr && g_onePassColour != nullptr && g_onePassShadow != nullptr && g_onePassShadowColour != nullptr) {
		return true;
	}
	if (g_onePassFailed) {
		return false;
	}
	if (FAILED(device->CreateVertexShader(reinterpret_cast<const DWORD*>(shaders::kLighting30InstancedPlain), &g_onePassPlain)) ||
	    FAILED(device->CreateVertexShader(reinterpret_cast<const DWORD*>(shaders::kLighting30InstancedColour), &g_onePassColour)) ||
	    FAILED(device->CreateVertexShader(reinterpret_cast<const DWORD*>(shaders::kLighting30InstancedShadow), &g_onePassShadow)) ||
	    FAILED(device->CreateVertexShader(reinterpret_cast<const DWORD*>(shaders::kLighting30InstancedShadowColour), &g_onePassShadowColour))) {
		ReleaseIf(g_onePassPlain);
		ReleaseIf(g_onePassColour);
		ReleaseIf(g_onePassShadow);
		ReleaseIf(g_onePassShadowColour);
		g_onePassPlain = nullptr;
		g_onePassColour = nullptr;
		g_onePassShadow = nullptr;
		g_onePassShadowColour = nullptr;
		g_onePassFailed = true;
		return false;
	}
	return true;
}

// The instanced declaration for the device's current one: its elements, then
// the instance rows as TEXCOORD5..7 on the first stream it does not use.
const Declaration* DeclarationFor(IDirect3DDevice9* device, IDirect3DVertexDeclaration9* original) {
	if (original == nullptr) {
		return nullptr;
	}
	for (std::uint32_t i = 0; i < g_declarationCount; ++i) {
		if (g_declarations[i].original == original) {
			return g_declarations[i].instanced != nullptr ? &g_declarations[i] : nullptr;
		}
	}
	if (g_declarationCount == kDeclarations) {
		return nullptr;
	}
	D3DVERTEXELEMENT9 elements[MAXD3DDECLLENGTH + 5];
	UINT count = 0;
	Declaration& d = g_declarations[g_declarationCount++];
	original->AddRef();
	d.original = original;
	if (FAILED(original->GetDeclaration(nullptr, &count)) || count == 0 || count > MAXD3DDECLLENGTH + 1 ||
	    FAILED(original->GetDeclaration(elements, &count))) {
		return nullptr;
	}
	UINT n = count - 1;  // without D3DDECL_END
	std::uint32_t highest = 0;
	for (UINT i = 0; i < n; ++i) {
		if (elements[i].Usage == D3DDECLUSAGE_TEXCOORD && elements[i].UsageIndex >= 4) {
			return nullptr;  // the slots the instance rows take
		}
		d.streams |= 1u << elements[i].Stream;
		highest = elements[i].Stream > highest ? elements[i].Stream : highest;
	}
	d.instanceStream = highest + 1;
	if (d.instanceStream >= 16) {
		return nullptr;
	}
	for (BYTE row = 0; row < 4; ++row) {  // TEXCOORD5..7 the world rows, TEXCOORD4 the absolute translation and scale
		elements[n++] = D3DVERTEXELEMENT9{static_cast<WORD>(d.instanceStream), static_cast<WORD>(16 * row), D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT,
		                                  D3DDECLUSAGE_TEXCOORD, static_cast<BYTE>(row < 3 ? 5 + row : 4)};
	}
	elements[n] = D3DVERTEXELEMENT9{0xFF, 0, D3DDECLTYPE_UNUSED, 0, 0, 0};
	if (FAILED(device->CreateVertexDeclaration(elements, &d.instanced))) {
		d.instanced = nullptr;
		return nullptr;
	}
	return &d;
}

// ---- The device's Reset ------------------------------------------------------------

constexpr std::uint32_t kDeviceResetSlot = 16;  // IDirect3DDevice9::Reset (d3d9.h's method order)
using ResetFn = HRESULT(__stdcall*)(IDirect3DDevice9* self, D3DPRESENT_PARAMETERS* parameters);
ResetFn g_originalReset = nullptr;
bool g_resetTried = false;

HRESULT __stdcall HookedReset(IDirect3DDevice9* self, D3DPRESENT_PARAMETERS* parameters) {
	if (self == g_device) {
		ReleaseIf(g_instances);  // the default-pool buffer; the programs and declarations are not pool objects
		g_instances = nullptr;
		g_instanceNext = 0;
	}
	return g_originalReset(self, parameters);
}

}  // namespace

bool ReadDeviceState(std::uint32_t device, DeviceState* out) {
	IDirect3DDevice9* d = AsDevice(device);
	if (d == nullptr || FAILED(d->GetVertexShaderConstantF(0, &out->vs[0][0], kVertexRegisters)) ||
	    FAILED(d->GetPixelShaderConstantF(1, out->ps[0], 1)) || FAILED(d->GetPixelShaderConstantF(2, out->ps[1], 1)) ||
	    FAILED(d->GetPixelShaderConstantF(7, out->ps[2], 1))) {
		return false;
	}
	constexpr DWORD kStages[4] = {0, 1, 6, 7};
	for (int i = 0; i < 4; ++i) {
		IDirect3DBaseTexture9* texture = nullptr;
		d->GetTexture(kStages[i], &texture);
		out->textures[i] = Identity(texture);
		ReleaseIf(texture);
	}
	IDirect3DVertexShader9* vs = nullptr;
	IDirect3DPixelShader9* ps = nullptr;
	IDirect3DVertexDeclaration9* decl = nullptr;
	d->GetVertexShader(&vs);
	d->GetPixelShader(&ps);
	d->GetVertexDeclaration(&decl);
	out->vertexShader = EngineProgram(vs);
	out->pixelShader = Identity(ps);
	out->declaration = Identity(decl);
	ReleaseIf(vs);
	ReleaseIf(ps);
	ReleaseIf(decl);
	return true;
}

bool ReadVertexRegisters(std::uint32_t device, float (&out)[kVertexRegisters][4]) {
	IDirect3DDevice9* d = AsDevice(device);
	return d != nullptr && SUCCEEDED(d->GetVertexShaderConstantF(0, &out[0][0], kVertexRegisters));
}

ProgramKind ProgramKindOf(std::uint32_t device) {
	IDirect3DDevice9* d = AsDevice(device);
	if (d == nullptr) {
		return ProgramKind::kNone;
	}
	IDirect3DVertexShader9* vs = nullptr;
	d->GetVertexShader(&vs);
	const auto vertex = static_cast<ProgramKind>(
	    MemoisedKind(g_vertexMemo, Identity(vs), StereoTwinOriginalOf, [](std::uint32_t object) { return KindOfVertex(AsVertexShader(object)); }));
	ReleaseIf(vs);
	if (OnePass(vertex)) {
		return DeviceIsDxvk(device) ? vertex : ProgramKind::kNone;
	}
	if (vertex != ProgramKind::kSls2003) {
		return ProgramKind::kNone;
	}
	IDirect3DPixelShader9* ps = nullptr;
	d->GetPixelShader(&ps);
	const bool pixel = MemoisedKind(g_pixelMemo, Identity(ps), Itself, [](std::uint32_t object) { return KindOfPixel(AsPixelShader(object)); }) ==
	                   static_cast<std::uint8_t>(ProgramKind::kSls2003);
	ReleaseIf(ps);
	return pixel ? ProgramKind::kSls2003 : ProgramKind::kNone;
}

void DescribeVertexProgram(std::uint32_t device, std::uint32_t* size, std::uint32_t* hash) {
	*size = 0;
	*hash = 0;
	IDirect3DDevice9* d = AsDevice(device);
	if (d == nullptr) {
		return;
	}
	IDirect3DVertexShader9* vs = nullptr;
	d->GetVertexShader(&vs);
	if (!CodeKey(AsVertexShader(EngineProgram(vs)), size, hash)) {
		*size = 0;
		*hash = 0;
	}
	ReleaseIf(vs);
}

bool DeviceIsDxvk(std::uint32_t device) {
	static std::uint32_t asked = 0;
	static bool dxvk = false;
	if (device == asked) {
		return dxvk;
	}
	asked = device;
	IDirect3DDevice9* d = AsDevice(device);
	static const GUID kInteropDevice = {0x2eaa4b89, 0x0107, 0x4bdb, {0x87, 0xf7, 0x0f, 0x54, 0x1c, 0x49, 0x3c, 0xe0}};
	IUnknown* interop = nullptr;
	dxvk = d != nullptr && SUCCEEDED(d->QueryInterface(kInteropDevice, reinterpret_cast<void**>(&interop))) && interop != nullptr;
	ReleaseIf(interop);
	return dxvk;
}

bool ReadOnePassState(std::uint32_t device, OnePassState* out) {
	IDirect3DDevice9* d = AsDevice(device);
	if (d == nullptr || FAILED(d->GetVertexShaderConstantF(0, &out->vs[0][0], kOnePassVertexRegisters)) ||
	    FAILED(d->GetPixelShaderConstantF(0, &out->ps[0][0], kOnePassPixelRegisters))) {
		return false;
	}
	for (DWORD stage = 0; stage < 2; ++stage) {
		IDirect3DBaseTexture9* texture = nullptr;
		d->GetTexture(stage, &texture);
		out->textures[stage] = Identity(texture);
		ReleaseIf(texture);
	}
	IDirect3DVertexShader9* vs = nullptr;
	IDirect3DPixelShader9* ps = nullptr;
	IDirect3DVertexDeclaration9* decl = nullptr;
	d->GetVertexShader(&vs);
	d->GetPixelShader(&ps);
	d->GetVertexDeclaration(&decl);
	out->vertexShader = EngineProgram(vs);
	out->pixelShader = Identity(ps);
	out->declaration = Identity(decl);
	ReleaseIf(vs);
	ReleaseIf(ps);
	ReleaseIf(decl);
	return true;
}

bool WriteInstances(std::uint32_t device, const InstanceData* rows, std::uint32_t count, std::uint32_t* first) {
	IDirect3DDevice9* d = AsDevice(device);
	if (d == nullptr || count == 0 || count > kInstanceCapacity || !EnsurePrograms(d)) {
		return false;
	}
	if (g_instances == nullptr) {
		if (FAILED(d->CreateVertexBuffer(kInstanceCapacity * kInstanceStride, D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, 0, D3DPOOL_DEFAULT, &g_instances, nullptr))) {
			g_instances = nullptr;
			return false;
		}
		g_instanceNext = kInstanceCapacity;  // the first lock discards
	}
	DWORD flags = D3DLOCK_NOOVERWRITE;
	if (g_instanceNext + count > kInstanceCapacity) {
		g_instanceNext = 0;
		flags = D3DLOCK_DISCARD;
	}
	void* data = nullptr;
	if (FAILED(g_instances->Lock(g_instanceNext * kInstanceStride, count * kInstanceStride, &data, flags)) || data == nullptr) {
		return false;
	}
	std::memcpy(data, rows, count * kInstanceStride);
	g_instances->Unlock();
	*first = g_instanceNext;
	g_instanceNext += count;
	return true;
}

bool DrawInstanced(std::uint32_t device, const Derived& derived, const float (&registers)[kVertexRegisters][4], float shadowMode, std::uint32_t first,
                   std::uint32_t count, const IndexedCall& call, Fallback* why) {
	IDirect3DDevice9* d = AsDevice(device);
	*why = Fallback::kDevice;
	if (d == nullptr || d != g_device || g_instances == nullptr || !EnsurePrograms(d)) {
		return false;
	}
	IDirect3DVertexDeclaration9* original = nullptr;
	d->GetVertexDeclaration(&original);
	const Declaration* decl = DeclarationFor(d, original);
	ReleaseIf(original);  // the table holds its own reference
	if (decl == nullptr) {
		return false;
	}
	IDirect3DVertexShader9* vs = nullptr;
	IDirect3DPixelShader9* ps = nullptr;
	d->GetVertexShader(&vs);
	d->GetPixelShader(&ps);
	// The second eye through the twin ([Route] StereoTwin=2): the device holds
	// the first eye's registers, and this program has no twin - D goes into
	// the matrix (StereoTwin.h).
	float viewProj[4][4];
	std::memcpy(viewProj, derived.viewProj, sizeof(viewProj));
	stereo_twin::Shift shift;
	if (StereoTwinSecondEye(&shift)) {
		stereo_twin::AddShift(&viewProj[0][0], shift);
	}
	d->SetVertexShaderConstantF(kRegisterViewProj, &viewProj[0][0], 4);
	d->SetVertexShaderConstantF(kRegisterLight, derived.light, 1);
	d->SetVertexShaderConstantF(kRegisterShadow, &derived.shadow[0][0], 4);
	const float mode[4] = {shadowMode, 0.0f, 0.0f, 0.0f};
	d->SetVertexShaderConstantF(kRegisterShadowMode, mode, 1);
	d->SetVertexDeclaration(decl->instanced);
	d->SetVertexShader(g_vertexShader);
	d->SetPixelShader(g_pixelShader);
	for (UINT stream = 0; stream < 16; ++stream) {
		if ((decl->streams >> stream) & 1u) {
			d->SetStreamSourceFreq(stream, D3DSTREAMSOURCE_INDEXEDDATA | count);
		}
	}
	d->SetStreamSource(decl->instanceStream, g_instances, first * kInstanceStride, kInstanceStride);
	d->SetStreamSourceFreq(decl->instanceStream, D3DSTREAMSOURCE_INSTANCEDATA | 1u);
	const HRESULT drawn = d->DrawIndexedPrimitive(static_cast<D3DPRIMITIVETYPE>(call.type), call.base, call.minIndex, call.vertices, call.start, call.count);
	for (UINT stream = 0; stream < 16; ++stream) {
		if ((decl->streams >> stream) & 1u) {
			d->SetStreamSourceFreq(stream, 1);
		}
	}
	d->SetStreamSourceFreq(decl->instanceStream, 1);
	d->SetStreamSource(decl->instanceStream, nullptr, 0, 0);
	d->SetVertexDeclaration(decl->original);
	d->SetVertexShader(vs);
	d->SetPixelShader(ps);
	d->SetVertexShaderConstantF(0, &registers[0][0], kVertexRegisters);
	ReleaseIf(vs);
	ReleaseIf(ps);
	return SUCCEEDED(drawn);
}

bool DrawInstancedOnePass(std::uint32_t device, ProgramKind kind, std::uint32_t first, std::uint32_t count, const IndexedCall& call, Fallback* why) {
	IDirect3DDevice9* d = AsDevice(device);
	*why = Fallback::kDevice;
	if (d == nullptr || d != g_device || g_instances == nullptr || !OnePass(kind) || !EnsureOnePassPrograms(d)) {
		return false;
	}
	IDirect3DVertexDeclaration9* original = nullptr;
	d->GetVertexDeclaration(&original);
	const Declaration* decl = DeclarationFor(d, original);
	ReleaseIf(original);  // the table holds its own reference
	if (decl == nullptr) {
		return false;
	}
	IDirect3DVertexShader9* vs = nullptr;
	d->GetVertexShader(&vs);
	// The second eye through the twin: the leader's ModelViewProj on the
	// device is the first eye's; the program reads it as it is, so for the
	// draw it gets D on its four .w and back after (StereoTwin.h).
	stereo_twin::Shift shift;
	float firstEye[16];
	const bool shifted = StereoTwinSecondEye(&shift) && SUCCEEDED(d->GetVertexShaderConstantF(0, firstEye, 4));
	if (shifted) {
		float secondEye[16];
		std::memcpy(secondEye, firstEye, sizeof(secondEye));
		stereo_twin::AddShift(secondEye, shift);
		d->SetVertexShaderConstantF(0, secondEye, 4);
	}
	d->SetVertexDeclaration(decl->instanced);
	d->SetVertexShader(kind == ProgramKind::kSm3Colour         ? g_onePassColour
	                   : kind == ProgramKind::kSm3Shadow       ? g_onePassShadow
	                   : kind == ProgramKind::kSm3ShadowColour ? g_onePassShadowColour
	                                                           : g_onePassPlain);
	for (UINT stream = 0; stream < 16; ++stream) {
		if ((decl->streams >> stream) & 1u) {
			d->SetStreamSourceFreq(stream, D3DSTREAMSOURCE_INDEXEDDATA | count);
		}
	}
	d->SetStreamSource(decl->instanceStream, g_instances, first * kInstanceStride, kInstanceStride);
	d->SetStreamSourceFreq(decl->instanceStream, D3DSTREAMSOURCE_INSTANCEDATA | 1u);
	const HRESULT drawn = d->DrawIndexedPrimitive(static_cast<D3DPRIMITIVETYPE>(call.type), call.base, call.minIndex, call.vertices, call.start, call.count);
	for (UINT stream = 0; stream < 16; ++stream) {
		if ((decl->streams >> stream) & 1u) {
			d->SetStreamSourceFreq(stream, 1);
		}
	}
	d->SetStreamSourceFreq(decl->instanceStream, 1);
	d->SetStreamSource(decl->instanceStream, nullptr, 0, 0);
	d->SetVertexDeclaration(decl->original);
	d->SetVertexShader(vs);
	if (shifted) {
		d->SetVertexShaderConstantF(0, firstEye, 4);
	}
	ReleaseIf(vs);
	return SUCCEEDED(drawn);
}

// Once: a second hook on the same slot would call itself through the first
// (another hook that re-hooks whenever the slot is not its own loops the same way).
void EnsureDeviceResetHook(std::uint32_t device, LogFn log) {
	IDirect3DDevice9* d = AsDevice(device);
	if (g_resetTried || d == nullptr) {
		return;
	}
	g_resetTried = true;
	void** vtable = *reinterpret_cast<void***>(d);
	void* hook = reinterpret_cast<void*>(&HookedReset);
	g_originalReset = reinterpret_cast<ResetFn>(vtable[kDeviceResetSlot]);
	if (!SafeWrite(static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&vtable[kDeviceResetSlot])), &hook, sizeof(hook))) {
		g_originalReset = nullptr;
		log("Route: draw instancing - the device's vtable at %p could not be written; a device reset with the instance buffer made will fail",
		    static_cast<void*>(vtable));
		return;
	}
	log("Route: draw instancing - Reset hooked on the device's vtable at %p (slot %u held %p)", static_cast<void*>(vtable), kDeviceResetSlot,
	    reinterpret_cast<void*>(g_originalReset));
}

}  // namespace obng::plugin::draw_instancing
