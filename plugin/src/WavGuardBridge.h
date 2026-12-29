#pragma once

#include <cstdint>
#include <cstring>
#include "CodeWriter.h"
#include "engine/sound/WavGuardLogic.h"

namespace obng::plugin::wav_bridge {
namespace guard = engine::sound::wav_guard;
using Handle = std::uint32_t;

// Steam 1.2.0416 AudioManager::FillBufferFromWavFile 0x006AABD0.
// The call at 0x006AAD66 and the WINMM import at RVA 0x6282DC agree.
// The original checks the stack copy's tag at 0x006AAD6C. No archive or
// shared buffer is edited. The original handles both close and return.
constexpr Handle kFormat = 0x006AAD66;
constexpr Handle kReadSlot = 0x00A282DC;
using Read = std::int32_t(__stdcall*)(Handle, Handle, std::int32_t);
constexpr UInt8 kFormatBytes[] = {0xff, 0x15, 0xdc, 0x82, 0xa2, 0x00};

// The two paths reach 0x006AB11A with a zero already pushed. On Lock
// failure (0x006AAF9C) the format is still owned. On mmioAdvance failure
// 0x006AB0F1 frees it and 0x006AB116 unlocks. Return by the other error
// path at 0x006AAF57 or its close at 0x006AAF67. The call at 0x006AAF5F
// matches 0x006AB0C9 and the close import matches 0x006AAD77/0x006AB11B.
constexpr Handle kFailedLock = 0x006AAF9C;
constexpr Handle kFailedFill = 0x006AB11A;
constexpr Handle kFree = 0x006AAF57;
constexpr Handle kClose = 0x006AAF67;
constexpr UInt8 kLockBytes[] = {0x0f,0x8c,0x78,0x01,0x00,0x00};
constexpr UInt8 kFillBytes[] = {0x56,0xff,0x15,0xcc,0x82,0xa2,0x00};
static_assert(kFailedLock + sizeof(kLockBytes) + 0x178 == kFailedFill);
static_assert(kClose == kFree + 16 && sizeof(Handle) == 4);

inline void* Pointer(Handle address) {
	return reinterpret_cast<void*>(static_cast<std::uintptr_t>(address));
}

inline guard::Decision InspectRead(std::int32_t count, Handle dest) {
	guard::Pcm pcm{};
	if (count == sizeof(pcm)) std::memcpy(&pcm, Pointer(dest), sizeof(pcm));
	const auto result = guard::Inspect(count, pcm);
	if (guard::Reject(result)) {
		constexpr std::uint16_t unsupported = 0;
		std::memcpy(Pointer(dest), &unsupported, sizeof(unsupported));
	}
	return result;
}

inline bool Original(Handle start, Handle end, Handle expected) {
	const auto* bytes = static_cast<const UInt8*>(Pointer(start));
	Handle hash = 2166136261u;
	for (Handle i = 0; i < end-start; ++i) hash = (hash ^ bytes[i]) * 16777619u;
	return hash == expected;
}

inline bool OriginalBody() {
	// Leave room for SoundFileCache (0x006AAC4A), WavFill (0x006AAFB2)
	// and entry detours. Check the stack layout and both cleanup tails.
	return Original(0x006AAC50, 0x006AAFB2, 0xb4ce4ef5u) &&
	       Original(0x006AB003, 0x006AB126, 0xe6d948a6u);
}

constexpr UInt32 kStub = 19;
inline bool Emit(UInt8* bytes, UInt32 capacity, Handle base, Handle discard, Handle resume) {
	CodeWriter code(bytes, capacity, base);
	// At entry EBP holds the created buffer (0x006AAF28). The slot
	// saved at 0x006AAC05 is read at [ESP+0x28] by 0x006AAF05 with
	// the same stack depth, including one pending argument.
	constexpr UInt8 args[]{0x8b,0x4c,0x24,0x28, 0x8b,0xd5};  // ECX = slot, EDX = buffer
	code.Bytes(args, sizeof(args));
	code.CallRelative(discard);  // fastcall, preserves EBP, ESI, EDI and EBX
	code.AddStackPointer(4);
	code.JumpRelative(resume);
	return !code.Overflowed() && code.Size() == kStub;
}

struct Plan {
	UInt8 format[sizeof(kFormatBytes)]{0xe8,0,0,0,0,0x90};
	UInt8 lock[sizeof(kLockBytes)]{0x0f,0x8c};
	UInt8 fill[sizeof(kFillBytes)]{0xe9,0,0,0,0,0x90,0x90};

	Plan(Handle reader, Handle stubs) {
		const Handle f = reader - (kFormat + 5), l = stubs - (kFailedLock + 6);
		const Handle a = stubs + kStub - (kFailedFill + 5);
		std::memcpy(format+1, &f, 4);
		std::memcpy(lock+2, &l, 4);
		std::memcpy(fill+1, &a, 4);
	}

	enum class Result { Installed, Refused, WriteFailed, RollbackFailed };
	template <class Write>
	Result Apply(Write write) const {
		if (!OriginalBody()) return Result::Refused;
		if (!write(kFormat, format, sizeof(format))) return Result::WriteFailed;
		// Divert failed Lock first. Only the already-unlocked fill path
		// can enter the second stub after this succeeds.
		const bool first = write(kFailedLock, lock, sizeof(lock));
		if (first && write(kFailedFill, fill, sizeof(fill))) return Result::Installed;
		const bool restored = !first || write(kFailedLock, kLockBytes, sizeof(kLockBytes));
		const bool readBack = write(kFormat, kFormatBytes, sizeof(kFormatBytes));
		return restored && readBack ? Result::WriteFailed : Result::RollbackFailed;
	}
};
}  // namespace obng::plugin::wav_bridge
