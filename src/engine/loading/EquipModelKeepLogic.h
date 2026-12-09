#pragma once
// [Route] EquipModelKeep: the models an actor's equipment loads on the main thread are kept in the model map and,
// from the next session on, loaded before the first frame (the plugin's EquipModelKeep.cpp).
//
// Read 2026-12-09 (tes4decomp ModelLoader.cpp:4466, Oblivion.exe 1.2.416): ModelLoader::LoadFile 0x00439EB0,
// __thiscall(loader, path, marker, LOD fade mult, prepare) -> NiNode*, RET 0x10. On a miss in the model map it
// pauses the IO manager - a wait for whatever the loader's thread is in -, loads the file on the calling thread and
// resumes; every call adds a reference to the map's model, and the model leaves the map with its last reference.
// BipedAnim calls it when an actor takes a thing in hand: AttachBipedTorch (return address 0x0047A41A),
// AttachBipedWeapon (0x004798FA), AttachBipedShield (0x0047A086), LoadBipedParts (0x0047BF3E).
// Measured ([Probe] SlowCalls, the flight round the Imperial City, 2026-12-09): `Lights\Torch02.NIF` 12 to 56 ms,
// once or twice a flight (the torch goes with the NPC that carried it, the next one loads it again),
// `MOO\Crafting\Small\SkinningKnife.nif` 3 to 12 ms, shields and swords 3 to 5 ms.
//
// What the route does (class B: the same models, loaded at another time and kept):
// - a load from BipedAnim's code on the main thread in play (PlayGateLogic.h) that took kSlowMs or more is asked
//   for once more, which adds
//   the reference that keeps the model in the map for the session, and its line is written to the list;
// - at the first update step of a session the list's models are loaded the same way (the main menu waits for it).
// At most kMostKept models, the list's oldest lines dropped first. 64-bit clean: plain values, text lines.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace obng::engine::loading::equip_model_keep {

constexpr std::uint32_t kBipedBegin = 0x00477E90;  // BipedAnim's functions (tes4decomp BipedAnim.cpp): the first ...
constexpr std::uint32_t kBipedEnd = 0x0047C600;    // ... (BipedAnim::FindBipObject) to the function behind the last (LoadBipedParts 0x0047BC40)
constexpr double kSlowMs = 1.0;                    // a hit in the model map is microseconds
constexpr std::size_t kMostKept = 24;
constexpr std::size_t kPathSize = 260;

struct Entry {
	char path[kPathSize] = {};
	std::uint8_t marker = 0;
	std::uint32_t lodMult = 0;
	std::uint8_t prepare = 0;
};

constexpr bool FromBiped(std::uint32_t returnAddress) {
	return returnAddress >= kBipedBegin && returnAddress < kBipedEnd;
}

inline bool SamePath(const char* a, const char* b) {
	for (;; ++a, ++b) {
		char x = *a, y = *b;
		x = x == '/' ? '\\' : (x >= 'A' && x <= 'Z') ? static_cast<char>(x - 'A' + 'a') : x;
		y = y == '/' ? '\\' : (y >= 'A' && y <= 'Z') ? static_cast<char>(y - 'A' + 'a') : y;
		if (x != y) {
			return false;
		}
		if (x == '\0') {
			return true;
		}
	}
}

// The kept models, the oldest first.
class List {
public:
	std::size_t Size() const { return count_; }
	const Entry& At(std::size_t index) const { return entries_[index]; }

	bool Has(const char* path) const {
		for (std::size_t i = 0; i < count_; ++i) {
			if (SamePath(entries_[i].path, path)) {
				return true;
			}
		}
		return false;
	}

	// Adds a model; false for one that is there, for no path or one that does not fit. With the list full the
	// oldest line goes (its model stays kept for this session; the next one does not load it).
	bool Add(const char* path, bool marker, std::uint32_t lodMult, bool prepare) {
		if (path == nullptr || path[0] == '\0' || std::strlen(path) >= kPathSize || std::strpbrk(path, "\r\n") != nullptr || Has(path)) {
			return false;
		}
		if (count_ == kMostKept) {
			for (std::size_t i = 1; i < count_; ++i) {
				entries_[i - 1] = entries_[i];
			}
			--count_;
		}
		Entry& entry = entries_[count_++];
		std::strcpy(entry.path, path);
		entry.marker = marker ? 1 : 0;
		entry.lodMult = lodMult;
		entry.prepare = prepare ? 1 : 0;
		return true;
	}

private:
	Entry entries_[kMostKept];
	std::size_t count_ = 0;
};

// Whether a load is kept: from BipedAnim, on the main thread, slow, not kept yet.
inline bool Keeps(const List& list, std::uint32_t returnAddress, bool mainThread, double ms, const char* path) {
	return mainThread && FromBiped(returnAddress) && ms >= kSlowMs && path != nullptr && !list.Has(path);
}

// A line of the list's file: "<marker> <LOD mult> <prepare> <path>".
inline int FormatLine(const Entry& entry, char* out, std::size_t size) {
	return std::snprintf(out, size, "%u %u %u %s\r\n", static_cast<unsigned>(entry.marker), static_cast<unsigned>(entry.lodMult),
	                     static_cast<unsigned>(entry.prepare), entry.path);
}

// Reads the file's text into the list; lines that are not of the shape are left out. Returns the lines taken.
inline std::size_t Parse(const char* text, List& list) {
	std::size_t taken = 0;
	while (text != nullptr && *text != '\0') {
		const char* end = std::strpbrk(text, "\r\n");
		const std::size_t length = end != nullptr ? static_cast<std::size_t>(end - text) : std::strlen(text);
		char line[kPathSize + 32];
		if (length > 0 && length < sizeof(line)) {
			std::memcpy(line, text, length);
			line[length] = '\0';
			unsigned marker = 0, lod = 0, prepare = 0;
			int at = 0;
			if (std::sscanf(line, "%u %u %u %n", &marker, &lod, &prepare, &at) == 3 && at > 0 && marker <= 1 && prepare <= 1 && lod <= 16
			    && list.Add(line + at, marker != 0, lod, prepare != 0)) {
				++taken;
			}
		}
		text += length;
		while (*text == '\r' || *text == '\n') {
			++text;
		}
	}
	return taken;
}

}  // namespace obng::engine::loading::equip_model_keep
