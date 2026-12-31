#include "Check.h"
#include "WaterReflectionMapLogic.h"

#include <cstring>
#include <initializer_list>

namespace wm = obng::plugin::water_map;

namespace {

using Site = std::uint8_t[sizeof(wm::kSiteBytes)];

wm::Action With(std::uint32_t wanted, std::uint32_t there, int changed = -1) {
	Site site;
	std::memcpy(site, wm::kSiteBytes, sizeof(site));
	std::memcpy(site + wm::kSizeOffset, &there, 4);
	if (changed >= 0) {
		site[changed] ^= 0xFF;
	}
	return wm::Decide(wanted, site);
}

}  // namespace

int main() {
	Check(wm::kSiteBytes[wm::kSizeOffset - 1] == 0x68, "the size is the operand of the push");
	Check(With(0, 256) == wm::Action::kKeep, "0 keeps the game's");
	Check(With(256, 256) == wm::Action::kKeep, "256 is the game's");
	Check(With(0, 1024) == wm::Action::kKeep, "off touches nobody's size");
	for (std::uint32_t size : {512u, 1024u, 2048u, 4096u}) {
		Check(With(size, 256) == wm::Action::kPatch, "a size over the game's");
	}
	for (std::uint32_t size : {1u, 128u, 257u, 1000u, 3072u, 8192u, 0x80000000u, 0xFFFFFFFFu}) {
		Check(With(size, 256) == wm::Action::kNotASize, "not a size");
	}
	for (std::uint32_t there : {512u, 1024u, 2048u, 300u}) {
		Check(With(1024, there) == wm::Action::kOthersSize, "another plugin's size stays, the same one too");
	}
	for (int i = 0; i < static_cast<int>(sizeof(wm::kSiteBytes)); ++i) {
		const bool inSize = i >= static_cast<int>(wm::kSizeOffset) && i < static_cast<int>(wm::kSizeOffset) + 4;
		Check(With(1024, 256, i) == (inSize ? wm::Action::kOthersSize : wm::Action::kUnknownCode), "every byte around the size counts");
	}
	Check(wm::IsSize(wm::kDefaultSize) && wm::kDefaultSize != wm::kEngineSize, "the default is a size of its own");
	return Failures();
}
