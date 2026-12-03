#pragma once
// [Route] TextureUploadAhead (TextureUploadAhead.cpp): a managed texture's upload to the GPU done ahead of its
// first draw.
//
// Read (knowledge/background-loading.md): the engine creates a texture on the loader's thread, whole, under the
// renderer's lock (NiDX9Renderer +0x180: 0x00763560 -> 0x00761270, 0x007635C0 -> 0x00774550) in the managed pool.
// DXVK uploads a managed texture at the first draw that has it bound (D3D9 PrepareDraw -> UploadManagedTextures;
// DeepWiki on doitsujin/dxvk, 2026-12-03), on the render thread: the first look in a new direction pays for every
// texture not drawn before in one frame (Anvil's harbour: single scene passes of 12 - 32 ms against 4.4, run
// obng-profile-anvil-harbour/20261203-102701). IDirect3DBaseTexture9::PreLoad does the same upload when called.
//
// The route notes every managed texture created by a thread that holds the renderer's lock (so it is whole when the
// lock is left), and at each step's start, holding that lock itself, pre-loads the noted ones within a budget.
// Class B: the same uploads at another time; the picture is the gate.
//
// The decisions over plain values; 64-bit clean (a texture is an opaque handle here).
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::plugin::texture_upload_ahead {

enum class Mode : std::uint8_t {
	kOff = 0,
	kCount = 1,  // the textures noted and counted, none pre-loaded
	kOn = 2,
};

constexpr Mode ModeOf(int value) {
	return value == 1 ? Mode::kCount : value == 2 ? Mode::kOn : Mode::kOff;
}

constexpr std::uint32_t kPoolManaged = 1;  // D3DPOOL_MANAGED

// A created texture is noted when it is managed and its creator holds the renderer's lock: the engine fills it
// before it leaves the lock. `lockOwner` is the lock's owner field (0 when free).
constexpr bool Noted(std::uint32_t pool, std::uint32_t lockOwner, std::uint32_t thisThread) {
	return pool == kPoolManaged && lockOwner != 0 && lockOwner == thisThread;
}

// D3DFORMAT values the game's textures use.
constexpr std::uint32_t FourCc(char a, char b, char c, char d) {
	return static_cast<std::uint32_t>(static_cast<unsigned char>(a)) | static_cast<std::uint32_t>(static_cast<unsigned char>(b)) << 8 |
	       static_cast<std::uint32_t>(static_cast<unsigned char>(c)) << 16 | static_cast<std::uint32_t>(static_cast<unsigned char>(d)) << 24;
}

// Bits a pixel; 32 for what is not listed (an estimate for the budget, never for a copy).
constexpr std::uint32_t BitsPerPixel(std::uint32_t format) {
	if (format == FourCc('D', 'X', 'T', '1')) {
		return 4;
	}
	if (format == FourCc('D', 'X', 'T', '2') || format == FourCc('D', 'X', 'T', '3') || format == FourCc('D', 'X', 'T', '4') ||
	    format == FourCc('D', 'X', 'T', '5')) {
		return 8;
	}
	switch (format) {
		case 20:  // R8G8B8
			return 24;
		case 23: case 24: case 25: case 26: case 51: case 60:  // R5G6B5, X1R5G5B5, A1R5G5B5, A4R4G4B4, A8L8, V8U8
			return 16;
		case 28: case 50:  // A8, L8
			return 8;
		default:
			return 32;
	}
}

// The texture's bytes: the top level, a third more for a mip chain (levels other than 1), six faces for a cube.
constexpr std::uint64_t EstimatedBytes(std::uint32_t width, std::uint32_t height, std::uint32_t levels, std::uint32_t format, bool cube) {
	const std::uint64_t top = static_cast<std::uint64_t>(width) * height * BitsPerPixel(format) / 8;
	const std::uint64_t chain = levels == 1 ? top : top + top / 3;
	return cube ? chain * 6 : chain;
}

struct Entry {
	std::uint32_t texture = 0;
	std::uint32_t frame = 0;  // the step it was noted in
	std::uint64_t bytes = 0;
};

// The noted textures in the order created. Every call is made under the renderer's lock (the note by the creator, the
// take by the step's hook), so there is no lock of its own.
class Queue {
public:
	static constexpr std::uint32_t kCapacity = 4096;  // a power of two

	// False when full: the caller lets the texture go (it is uploaded at its first draw, as without the route).
	bool Push(const Entry& e) {
		if (tail_ - head_ >= kCapacity) {
			return false;
		}
		entries_[tail_++ & (kCapacity - 1)] = e;
		return true;
	}

	std::uint32_t Size() const { return tail_ - head_; }
	const Entry& Front() const { return entries_[head_ & (kCapacity - 1)]; }
	void Pop() { ++head_; }

private:
	Entry entries_[kCapacity] = {};
	std::uint32_t head_ = 0;
	std::uint32_t tail_ = 0;
};

struct Budget {
	std::uint64_t bytes = 4u << 20;    // a step
	std::uint32_t minAgeSteps = 2;     // a texture waits this many steps after its creation
};

// Whether the queue's first texture is taken now. The first of a step is taken whatever its size (a texture larger
// than the budget would never go otherwise); after it only what fits the bytes left. `overTime`: the step's time
// budget is used up (checked by the caller's clock between two textures).
constexpr bool TakeNow(const Entry& front, std::uint32_t step, const Budget& budget, std::uint64_t bytesTaken, std::uint32_t taken, bool overTime) {
	if (step - front.frame < budget.minAgeSteps) {
		return false;
	}
	if (taken == 0) {
		return true;
	}
	return !overTime && bytesTaken + front.bytes <= budget.bytes;
}

struct Counts {
	std::uint64_t steps = 0;
	std::uint64_t created = 0;         // CreateTexture / CreateCubeTexture calls seen
	std::uint64_t noted = 0;
	std::uint64_t notedBytes = 0;
	std::uint64_t dropped = 0;         // the queue was full
	std::uint64_t preloaded = 0;
	std::uint64_t preloadedBytes = 0;
	std::uint64_t ticks = 0;           // in the pre-loads
	std::uint64_t longestTicks = 0;    // one step's
	std::uint64_t lockBusy = 0;        // steps that found the renderer's lock held and did nothing
	std::uint64_t stepsWithWork = 0;
};

inline int FormatSummary(const Counts& c, Mode mode, std::uint32_t waiting, double ticksPerMs, char* out, std::size_t size) {
	const double ms = ticksPerMs > 0.0 ? static_cast<double>(c.ticks) / ticksPerMs : 0.0;
	const double longest = ticksPerMs > 0.0 ? static_cast<double>(c.longestTicks) / ticksPerMs : 0.0;
	const double mb = 1.0 / (1024.0 * 1024.0);
	return std::snprintf(out, size,
	                     "Route: texture upload ahead (%s) - %llu steps; textures created %llu, noted %llu (%.1f MB), dropped %llu; pre-loaded %llu "
	                     "(%.1f MB) in %llu steps, %.2f ms in all, the longest step %.2f ms; %llu steps found the renderer's lock held; %u waiting",
	                     mode == Mode::kOn ? "on" : mode == Mode::kCount ? "counting only" : "off", static_cast<unsigned long long>(c.steps),
	                     static_cast<unsigned long long>(c.created), static_cast<unsigned long long>(c.noted), static_cast<double>(c.notedBytes) * mb,
	                     static_cast<unsigned long long>(c.dropped), static_cast<unsigned long long>(c.preloaded), static_cast<double>(c.preloadedBytes) * mb,
	                     static_cast<unsigned long long>(c.stepsWithWork), ms, longest, static_cast<unsigned long long>(c.lockBusy), waiting);
}

}  // namespace obng::plugin::texture_upload_ahead
