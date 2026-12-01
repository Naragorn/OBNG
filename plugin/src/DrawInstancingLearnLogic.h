#pragma once
// [Route] DrawInstancing's learning line (DrawInstancing.cpp Learn): what the predictions were taught since the
// last summary - the device draws the learning was asked at, those whose shader was not the record's, the notes
// by the kind of programs found (Lighting30InstancingLogic.h ProgramKind) and the vertex programs of the notes
// with no kind the instancing has, so that a pass it never predicts shows what it draws with. Plain values only.
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::plugin::draw_instancing {

struct LearnSeen {
	static constexpr int kKinds = 8;
	static constexpr int kPrograms = 8;
	std::uint32_t asked = 0;
	std::uint32_t otherShader = 0;
	std::uint32_t byKind[kKinds] = {};
	std::uint32_t madeUnstable = 0;            // notes that turned a stable prediction unstable
	std::uint32_t programs[kPrograms][3] = {};  // with no kind: size, FNV-1a and count of the first eight vertex programs seen
	bool dxvk = false;

	void NoteKind(int kind) { ++byKind[kind & (kKinds - 1)]; }

	// A note with no kind: its vertex program counted (beyond the first eight distinct ones: not kept).
	void NoteUnknown(std::uint32_t size, std::uint32_t hash) {
		for (auto& p : programs) {
			if (p[2] == 0 || (p[0] == size && p[1] == hash)) {
				p[0] = size, p[1] = hash, ++p[2];
				return;
			}
		}
	}
};

inline void FormatLearnSeen(const LearnSeen& s, char* out, std::size_t size) {
	int at = std::snprintf(out, size,
	                       "Route: draw instancing learning - asked at %u device draws, %u with another shader than the record's; the device DXVK's %u; "
	                       "notes by kind none %u, SLS2003 %u, SM3000 %u, SM3002 %u, SM3004 %u, SM3006 %u; %u made a prediction unstable; the vertex "
	                       "programs of the notes with no kind (bytes/FNV-1a x count):",
	                       s.asked, s.otherShader, s.dxvk ? 1u : 0u, s.byKind[0], s.byKind[1], s.byKind[2], s.byKind[3], s.byKind[4], s.byKind[5],
	                       s.madeUnstable);
	for (const auto& p : s.programs) {
		if (p[2] != 0 && at > 0 && static_cast<std::size_t>(at) < size) {
			at += std::snprintf(out + at, size - static_cast<std::size_t>(at), " %u/%08X x%u", p[0], p[1], p[2]);
		}
	}
}

}  // namespace obng::plugin::draw_instancing
