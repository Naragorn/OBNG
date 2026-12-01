#pragma once
// [Probe] DeviceCallCensus (DeviceCallCensus.cpp): every call into the Direct3D 9 device and into its buffers',
// textures', surfaces' and queries' locks counted, by what a device thread would have to do with it - the question
// behind the performance backlog's lever a1 (a thread of its own issuing the device calls): which calls could be
// queued and which make the caller wait for the queue.
//
//   queued     a call with no answer (Set*, Draw*, Clear, BeginScene ...): put into the queue
//   state      a Get* of the device's state: answered from a copy of the state the queue holds
//   creates    Create* and Get*s that hand out an object: made on the calling thread, under the device's lock
//   refcount   QueryInterface, AddRef, Release
//   renamed    a lock with DISCARD or NOOVERWRITE: the caller can be handed fresh memory, copied in by the queue
//   in place   a lock without them, or a texture's / surface's lock: waits until the queue has used the resource
//   reads      a lock READONLY, GetRenderTargetData, GetFrontBufferData, a query's GetData: waits for the queue
//              to run up to the call - a full drain
//
// By caller (the module of the return address: Oblivion.exe, OBNG.dll, OBVR.dll, any other) and by thread (the
// render thread - the one that presents - or another). A frame is a Present on the render thread.
//
// 64-bit clean: plain values only.
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::plugin::device_call_census {

// IDirect3DDevice9's methods in d3d9.h's order (0 .. 118), then the resources' locks.
constexpr std::uint32_t kDeviceSlots = 119;
enum ResourceCall : std::uint32_t {
	kVertexBufferLock = kDeviceSlots,
	kVertexBufferUnlock,
	kIndexBufferLock,
	kIndexBufferUnlock,
	kTextureLockRect,
	kTextureUnlockRect,
	kCubeTextureLockRect,
	kCubeTextureUnlockRect,
	kSurfaceLockRect,
	kSurfaceUnlockRect,
	kSurfaceGetDC,
	kQueryIssue,
	kQueryGetData,
	kCalls,
};

constexpr std::uint32_t kPresentSlot = 17;

constexpr const char* kDeviceNames[kDeviceSlots] = {
    "QueryInterface", "AddRef", "Release", "TestCooperativeLevel", "GetAvailableTextureMem", "EvictManagedResources", "GetDirect3D",
    "GetDeviceCaps", "GetDisplayMode", "GetCreationParameters", "SetCursorProperties", "SetCursorPosition", "ShowCursor",
    "CreateAdditionalSwapChain", "GetSwapChain", "GetNumberOfSwapChains", "Reset", "Present", "GetBackBuffer", "GetRasterStatus",
    "SetDialogBoxMode", "SetGammaRamp", "GetGammaRamp", "CreateTexture", "CreateVolumeTexture", "CreateCubeTexture",
    "CreateVertexBuffer", "CreateIndexBuffer", "CreateRenderTarget", "CreateDepthStencilSurface", "UpdateSurface", "UpdateTexture",
    "GetRenderTargetData", "GetFrontBufferData", "StretchRect", "ColorFill", "CreateOffscreenPlainSurface", "SetRenderTarget",
    "GetRenderTarget", "SetDepthStencilSurface", "GetDepthStencilSurface", "BeginScene", "EndScene", "Clear", "SetTransform",
    "GetTransform", "MultiplyTransform", "SetViewport", "GetViewport", "SetMaterial", "GetMaterial", "SetLight", "GetLight",
    "LightEnable", "GetLightEnable", "SetClipPlane", "GetClipPlane", "SetRenderState", "GetRenderState", "CreateStateBlock",
    "BeginStateBlock", "EndStateBlock", "SetClipStatus", "GetClipStatus", "GetTexture", "SetTexture", "GetTextureStageState",
    "SetTextureStageState", "GetSamplerState", "SetSamplerState", "ValidateDevice", "SetPaletteEntries", "GetPaletteEntries",
    "SetCurrentTexturePalette", "GetCurrentTexturePalette", "SetScissorRect", "GetScissorRect", "SetSoftwareVertexProcessing",
    "GetSoftwareVertexProcessing", "SetNPatchMode", "GetNPatchMode", "DrawPrimitive", "DrawIndexedPrimitive", "DrawPrimitiveUP",
    "DrawIndexedPrimitiveUP", "ProcessVertices", "CreateVertexDeclaration", "SetVertexDeclaration", "GetVertexDeclaration", "SetFVF",
    "GetFVF", "CreateVertexShader", "SetVertexShader", "GetVertexShader", "SetVertexShaderConstantF", "GetVertexShaderConstantF",
    "SetVertexShaderConstantI", "GetVertexShaderConstantI", "SetVertexShaderConstantB", "GetVertexShaderConstantB", "SetStreamSource",
    "GetStreamSource", "SetStreamSourceFreq", "GetStreamSourceFreq", "SetIndices", "GetIndices", "CreatePixelShader", "SetPixelShader",
    "GetPixelShader", "SetPixelShaderConstantF", "GetPixelShaderConstantF", "SetPixelShaderConstantI", "GetPixelShaderConstantI",
    "SetPixelShaderConstantB", "GetPixelShaderConstantB", "DrawRectPatch", "DrawTriPatch", "DeletePatch", "CreateQuery",
};

constexpr const char* kResourceNames[kCalls - kDeviceSlots] = {
    "VB::Lock", "VB::Unlock", "IB::Lock", "IB::Unlock", "Texture::LockRect", "Texture::UnlockRect", "CubeTexture::LockRect",
    "CubeTexture::UnlockRect", "Surface::LockRect", "Surface::UnlockRect", "Surface::GetDC", "Query::Issue", "Query::GetData",
};

inline const char* CallName(std::uint32_t id) {
	return id < kDeviceSlots ? kDeviceNames[id] : id < kCalls ? kResourceNames[id - kDeviceSlots] : "?";
}

enum Kind : std::uint32_t { kQueued, kState, kCreates, kRefcount, kRenamed, kInPlace, kReads, kKinds };
constexpr const char* kKindNames[kKinds] = {"queued", "state", "creates", "refcount", "renamed", "in place", "reads"};

enum Caller : std::uint32_t { kExe, kObng, kObvr, kOther, kCallers };
constexpr const char* kCallerNames[kCallers] = {"Oblivion.exe", "OBNG", "OBVR", "other"};

// D3DLOCK_* (d3d9types.h).
constexpr std::uint32_t kLockReadOnly = 0x10;
constexpr std::uint32_t kLockNoOverwrite = 0x1000;
constexpr std::uint32_t kLockDiscard = 0x2000;

constexpr bool StartsWith(const char* s, const char* prefix) {
	for (; *prefix != '\0'; ++s, ++prefix) {
		if (*s != *prefix) {
			return false;
		}
	}
	return true;
}

// What a device thread would do with the call; `flags` is the lock's or GetData's flags (0 for the others).
constexpr Kind KindOf(std::uint32_t id, std::uint32_t flags) {
	switch (id) {
		case 0: case 1: case 2:
			return kRefcount;
		case 3: case 16: case 32: case 33: case 85:  // TestCooperativeLevel, Reset, GetRenderTargetData, GetFrontBufferData, ProcessVertices
		case kQueryGetData:
			return kReads;
		case kVertexBufferLock: case kIndexBufferLock:
			return (flags & kLockReadOnly) != 0 ? kReads : (flags & (kLockDiscard | kLockNoOverwrite)) != 0 ? kRenamed : kInPlace;
		case kTextureLockRect: case kCubeTextureLockRect: case kSurfaceLockRect:
			return (flags & kLockReadOnly) != 0 ? kReads : (flags & kLockDiscard) != 0 ? kRenamed : kInPlace;
		case kSurfaceGetDC:
			return kInPlace;
		case kVertexBufferUnlock: case kIndexBufferUnlock: case kTextureUnlockRect: case kCubeTextureUnlockRect: case kSurfaceUnlockRect:
		case kQueryIssue:
			return kQueued;
		case 6: case 14: case 18: case 38: case 40: case 64: case 88: case 93: case 101: case 105: case 108:  // hand out an object
			return kCreates;
		default:
			break;
	}
	if (id >= kDeviceSlots) {
		return kQueued;
	}
	const char* name = kDeviceNames[id];
	if (StartsWith(name, "Create")) {
		return kCreates;
	}
	if (StartsWith(name, "Get") || StartsWith(name, "Validate")) {
		return kState;
	}
	return kQueued;
}

class Census {
public:
	void Note(std::uint32_t id, Caller caller, bool renderThread, std::uint32_t flags) {
		if (id >= kCalls) {
			return;
		}
		const Kind kind = KindOf(id, flags);
		++calls_[id][renderThread ? 0 : 1];
		if (renderThread) {
			++byCaller_[id][caller];
		}
		++kinds_[kind][caller][renderThread ? 0 : 1];
		if (renderThread && id == kPresentSlot) {
			++frames_;
		}
	}

	std::uint64_t Frames() const { return frames_; }
	std::uint64_t Calls(std::uint32_t id, bool renderThread) const { return id < kCalls ? calls_[id][renderThread ? 0 : 1] : 0; }
	std::uint64_t RenderCalls(std::uint32_t id, Caller c) const { return id < kCalls ? byCaller_[id][c] : 0; }
	std::uint64_t Kinds(Kind k, Caller c, bool renderThread) const { return kinds_[k][c][renderThread ? 0 : 1]; }

	void Clear() { *this = Census{}; }

	// The window's line: per frame, the render thread's calls by kind (and the waits by caller), the other threads'
	// calls, and the render thread's commonest calls.
	int Format(char* out, std::size_t size, unsigned top) const {
		const double f = frames_ != 0 ? static_cast<double>(frames_) : 1.0;
		int at = std::snprintf(out, size, "Probe: device calls - %llu frames; a frame on the render thread:", static_cast<unsigned long long>(frames_));
		for (std::uint32_t k = 0; k < kKinds; ++k) {
			at = Append(out, size, at, " %s %.1f", kKindNames[k], KindTotal(static_cast<Kind>(k), true) / f);
		}
		at = Append(out, size, at, "; the waits (in place, reads) by caller:");
		for (std::uint32_t c = 0; c < kCallers; ++c) {
			const double waits = static_cast<double>(kinds_[kInPlace][c][0] + kinds_[kReads][c][0]) / f;
			at = Append(out, size, at, " %s %.1f", kCallerNames[c], waits);
		}
		at = Append(out, size, at, "; other threads a frame:");
		for (std::uint32_t k = 0; k < kKinds; ++k) {
			at = Append(out, size, at, " %s %.1f", kKindNames[k], KindTotal(static_cast<Kind>(k), false) / f);
		}
		at = Append(out, size, at, "; the render thread's waits:");
		at = ListWaits(out, size, at, f);
		at = Append(out, size, at, "; its commonest calls:");
		return ListTop(out, size, at, f, top);
	}

private:
	static int Append(char* out, std::size_t size, int at, const char* format, const char* name, double value) {
		if (at < 0 || static_cast<std::size_t>(at) >= size) {
			return at;
		}
		return at + std::snprintf(out + at, size - static_cast<std::size_t>(at), format, name, value);
	}
	static int Append(char* out, std::size_t size, int at, const char* format, const char* a, const char* b, double value) {
		if (at < 0 || static_cast<std::size_t>(at) >= size) {
			return at;
		}
		return at + std::snprintf(out + at, size - static_cast<std::size_t>(at), format, a, b, value);
	}
	static int Append(char* out, std::size_t size, int at, const char* text) {
		if (at < 0 || static_cast<std::size_t>(at) >= size) {
			return at;
		}
		return at + std::snprintf(out + at, size - static_cast<std::size_t>(at), "%s", text);
	}

	double KindTotal(Kind k, bool renderThread) const {
		std::uint64_t sum = 0;
		for (std::uint32_t c = 0; c < kCallers; ++c) {
			sum += kinds_[k][c][renderThread ? 0 : 1];
		}
		return static_cast<double>(sum);
	}

	// Every call that waited on the render thread by its name (a lock counts whatever its flags were: its name with
	// the waits among them is enough to find it).
	int ListWaits(char* out, std::size_t size, int at, double f) const {
		static constexpr std::uint32_t kWaitIds[] = {3, 16, 32, 33, 85, kVertexBufferLock, kIndexBufferLock, kTextureLockRect,
		                                             kCubeTextureLockRect, kSurfaceLockRect, kSurfaceGetDC, kQueryGetData};
		for (std::uint32_t id : kWaitIds) {
			if (calls_[id][0] != 0) {
				at = Append(out, size, at, " %s %.2f", CallName(id), static_cast<double>(calls_[id][0]) / f);
			}
		}
		return at;
	}

	std::uint32_t FirstCaller(std::uint32_t id) const {
		for (std::uint32_t c = 0; c < kCallers; ++c) {
			if (byCaller_[id][c] != 0) {
				return c;
			}
		}
		return kCallers;
	}

	int ListTop(char* out, std::size_t size, int at, double f, unsigned top) const {
		bool used[kCalls] = {};
		for (unsigned n = 0; n < top; ++n) {
			std::uint32_t best = kCalls;
			for (std::uint32_t id = 0; id < kCalls; ++id) {
				if (!used[id] && calls_[id][0] != 0 && (best == kCalls || calls_[id][0] > calls_[best][0])) {
					best = id;
				}
			}
			if (best == kCalls) {
				break;
			}
			used[best] = true;
			at = Append(out, size, at, " %s %.1f", CallName(best), static_cast<double>(calls_[best][0]) / f);
			at = Append(out, size, at, " (");
			for (std::uint32_t c = 0; c < kCallers; ++c) {
				if (byCaller_[best][c] != 0) {
					at = Append(out, size, at, "%s%s %.0f %%", c == FirstCaller(best) ? "" : ", ", kCallerNames[c], 100.0 * static_cast<double>(byCaller_[best][c]) / static_cast<double>(calls_[best][0]));
				}
			}
			at = Append(out, size, at, ")");
		}
		return at;
	}

	std::uint64_t calls_[kCalls][2] = {};
	std::uint64_t byCaller_[kCalls][kCallers] = {};  // the render thread's
	std::uint64_t kinds_[kKinds][kCallers][2] = {};
	std::uint64_t frames_ = 0;
};

}  // namespace obng::plugin::device_call_census
