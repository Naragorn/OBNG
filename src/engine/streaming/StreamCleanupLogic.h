#pragma once
// [Route] StreamCleanupNoWait: the main thread does not wait for NiStream's cleanup lock where it has nothing to
// do under it, or what it has to do can wait (the plugin's StreamCleanupNoWait.cpp).
//
// Read 2026-12-09 (Oblivion.exe 1.2.416; tes4decomp NiStream.cpp, NiSourceTexture.cpp): Gamebryo's one lock
// NiStream::ms_kCleanupCriticalSection 0x00B3FC00 is held by NiSourceTexture::PostLinkObject 0x007203F0 around
// CreateRendererData - on the loader's thread that is a texture read from its file and made on the device, 3 to
// 30 ms. Every NiStream takes the same lock to empty its top objects: at the start of a load
// (NiStream::RemoveAllObjects 0x00712930, from LoadStream) and in its destructor (0x00713CBD). A model's copy
// (NiObject::CreateDeepCopy) is a stream saved and loaded in memory, so every copy made on the main thread waits for
// the loader's texture. Measured ([Probe] LockCalls, the flight round the Imperial City, run
// obng-profile-ic-flight/20261209-093639): the lock 124 waits, 105.7 ms, the longest 30.7 ms; RemoveAllObjects 18
// waits 73.8 ms, the destructor 20 waits 31.9 ms; the frame at 20.7 s of every flight is one of them.
//
// After the first two changes the copies' wait moved on (run -094851: 34 waits, 120.9 ms, the longest 38 ms at
// 0x00714623 in LoadStream): the copy's own textures link through NiSourceTexture::PostLinkObject, which takes the
// lock for a CreateRendererData that does nothing when the texture has its renderer data - and a copy's textures
// are the model's own shared ones.
//
// What changes:
// - A texture linked with its renderer data there does not take the lock (CreateRendererData 0x00701C00 would
//   return at once; only where the vtable's slot is that function). Any thread.
// - A texture without renderer data linked on the main thread while another thread holds the lock: the link is
//   kept (the texture referenced) and made by the game's own function on a later frame when the lock is free, one
//   a frame. A texture drawn before that is made by the renderer at its first use, as any texture without preload.
// - A stream with no top objects does nothing under the lock (the loop over none): it is not taken. Any thread.
// - On the main thread with top objects (the destructor, and RemoveAllObjects at a load's start - a copy's stream
//   still holds the object it was saved from), the lock held by another thread: the top objects are taken out of
//   the stream and let go of on a later frame, under the lock, when it is free (the same release, later). With no
//   room to keep them the game's wait stays.
// - The end of a load on the main thread (NiStream::LoadStream's last step, FreeLoadData written out in it: the
//   stream's list of all the objects it read is emptied under the lock), the lock held by another thread: the same
//   - the objects are taken out of the list and let go of on a later frame. Measured 2026-12-09 on the flight round
//   the Imperial City ([Probe] HitchWatch, run obng-profile-ic-flight/20261209-130432 at 20.5 s; [Timed]
//   NiStream::LoadStream 21.6 - 33.7 ms in three flights at 20.6 s, 14.9 - 26.4 ms at 3.5 s and 48.1 s): a model's
//   copy on the main thread stood 18 ms and more in that enter (the return address 0x00714623), the loader holding
//   the lock around a texture's read.
// 64-bit clean: objects are handles of the plugin's.
#include <cstddef>
#include <cstdint>

namespace obng::engine::streaming::cleanup {

// Objects kept for a later release: a stream has one top object, rarely a few, but a load's end lets go of every
// object of the file (a model's blocks: some hundred, a large one a few thousand).
constexpr std::size_t kMostKept = 8192;

struct Counts {
	std::uint64_t emptySkips = 0;     // RemoveAllObjects with nothing to remove: the lock not taken
	std::uint64_t ownWay = 0;         // RemoveAllObjects with objects: the game's own way
	std::uint64_t removes = 0;        // RemoveAllObjects with objects on the main thread
	std::uint64_t destructors = 0;    // destructors seen on the main thread
	std::uint64_t loadEnds = 0;       // ends of a load with objects seen on the main thread
	std::uint64_t free = 0;           // of them: the lock was free, the game's own way
	std::uint64_t deferred = 0;       // the lock was held: the objects kept for later
	std::uint64_t nothing = 0;        // the lock was held and the stream had no top object
	std::uint64_t noRoom = 0;         // the lock was held and there was no room: the game's wait
	std::uint64_t released = 0;       // objects let go of on a later frame
	std::uint64_t busyFrames = 0;     // frames whose release found the lock held
	std::uint64_t texturesMade = 0;   // NiSourceTexture::PostLinkObject for a texture with renderer data: the lock not taken
	std::uint64_t texturesOnMain = 0; // ... without: the game's way, on the main thread
	std::uint64_t texturesOther = 0;  // ... on another thread
	std::uint64_t texturesLater = 0;  // ... on the main thread with the lock held: the link kept for a later frame
	std::uint64_t texturesLinkedLater = 0;
};

// What the destructor does on the main thread.
enum class Destructor : std::uint8_t { OwnWay, Skip, Defer };

constexpr Destructor Decide(bool lockFree, std::size_t objects, std::size_t kept) {
	if (lockFree) {
		return Destructor::OwnWay;
	}
	if (objects == 0) {
		return Destructor::Skip;
	}
	return kept + objects <= kMostKept ? Destructor::Defer : Destructor::OwnWay;
}

// The objects kept for a later release, first in first out.
class Kept {
public:
	constexpr std::size_t Size() const { return count_; }
	constexpr bool Add(std::uintptr_t object) {
		if (count_ >= kMostKept) {
			return false;
		}
		objects_[count_++] = object;
		return true;
	}
	constexpr std::uintptr_t At(std::size_t index) const { return objects_[index]; }
	constexpr void Clear() { count_ = 0; }
	constexpr void DropLast() { count_ -= count_ != 0 ? 1 : 0; }

private:
	std::uintptr_t objects_[kMostKept] = {};
	std::size_t count_ = 0;
};

}  // namespace obng::engine::streaming::cleanup
