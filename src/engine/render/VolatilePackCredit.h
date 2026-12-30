#pragma once
// Which volatile records get vertex buffers of their own - the decision, over plain values.
//
// The pack skip (VolatilePackLogic.h) needs buffers that survive a pack, so it moves a record from the engine's
// dynamic group to the unshared one. A skipped pack is then free, but a pack that still has to run is dearer than
// the game's: the dynamic group locks its ring with DISCARD, the unshared group's managed, write-only buffer is
// locked without flags, and 0x00776C90 then reads the whole buffer back into its staging block before the pack
// (read, re/functions/0x00776C90.md: no flag of 0x3000 set). A head that Reloaded E3 draws in turn with its 72-byte
// shadow layout and the game's 88-byte one is packed again at every change and never gets that price back.
//
// So a record earns its buffers: it stays in the ring, packed as the game packs it, until a run of packs would have
// been skipped, and it goes back once the packs that had to run outweigh the skipped ones. A record whose layout
// keeps changing never leaves the ring.
//
// 64-bit clean: no handle, no pointer.
#include <cstdint>

namespace obng::engine::render::volatile_pack {

// Two packs a frame and head are usual: a settled head has its buffers after about half a second at 60 fps.
inline constexpr std::uint8_t kCreditToOwn = 64;
// One pack that must run weighs as much as sixteen that are skipped. An assumption, not a measurement: the price of
// a managed lock is the driver's. A resting face changes about once in 28 packs (71-79 of about 2,100, run
// obng-heads-face/20261109-225212) and stays above it.
inline constexpr std::uint8_t kRepackPrice = 16;

class Credit {
public:
	// redundant: this pack writes, or would write, what the record's last one wrote.
	void Count(bool redundant) {
		if (redundant) {
			value_ = value_ < kCreditToOwn ? static_cast<std::uint8_t>(value_ + 1) : kCreditToOwn;
		} else {
			value_ = value_ > kRepackPrice ? static_cast<std::uint8_t>(value_ - kRepackPrice) : std::uint8_t{0};
		}
	}
	bool Earned() const { return value_ == kCreditToOwn; }
	bool Spent() const { return value_ == 0; }

private:
	std::uint8_t value_ = 0;
};

}  // namespace obng::engine::render::volatile_pack
