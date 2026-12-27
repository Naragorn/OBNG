#pragma once
// [Probe] DirectDrawCensus=1: how many of an eye pass's direct draws (vtable slots 90 / 91: trees, land, grass) could be one
// instanced draw - for docs/performance-backlog.md, "the woods at -27 -3", lead 1.
//
// One pass in kEvery; every drawn direct geometry is noted with what the device held at its draw: the model data, the two
// programs, the first eight textures, the alpha reference and the constants. Counted a census pass, by shader class:
//   - the draws, and the groups by data, by data and programs, by data, programs and textures (what one draw needs), the same
//     with the alpha reference (the trees' fade between two levels of detail is an alpha reference);
//   - for the groups of the last kind but one, which vertex and pixel registers differ from the group's first draw: that is
//     what an instance would have to carry.
// Plain values only; 64-bit clean (every handle a std::uint32_t).

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace obng::plugin::direct_draw_census {

constexpr std::uint32_t kEvery = 90;
constexpr std::size_t kVertexRegisters = 96;
constexpr std::size_t kPixelRegisters = 32;
constexpr std::size_t kTextures = 8;

struct Draw {
	std::uint32_t shaderClass = 0;
	std::uint32_t data = 0;
	std::uint32_t vertexProgram = 0;
	std::uint32_t pixelProgram = 0;
	std::uint32_t textures[kTextures] = {};
	std::uint32_t alphaReference = 0;
	bool strips = false;
	float vertex[kVertexRegisters][4] = {};
	float pixel[kPixelRegisters][4] = {};
};

inline bool SameData(const Draw& a, const Draw& b) { return a.data == b.data && a.shaderClass == b.shaderClass; }
inline bool SamePrograms(const Draw& a, const Draw& b) {
	return SameData(a, b) && a.vertexProgram == b.vertexProgram && a.pixelProgram == b.pixelProgram;
}
inline bool SameTextures(const Draw& a, const Draw& b) {
	return SamePrograms(a, b) && std::memcmp(a.textures, b.textures, sizeof(a.textures)) == 0;
}
inline bool SameAlpha(const Draw& a, const Draw& b) { return SameTextures(a, b) && a.alphaReference == b.alphaReference; }

struct ClassSum {
	std::uint32_t shaderClass = 0;
	bool strips = false;
	std::uint64_t draws = 0, byData = 0, byPrograms = 0, byTextures = 0, byAlpha = 0, runs = 0;
	std::uint32_t largest = 0;
	std::uint32_t vertexDiffers[kVertexRegisters] = {};  // draws whose register differs from their group's first
	std::uint32_t pixelDiffers[kPixelRegisters] = {};
};

class Census {
public:
	bool Due(std::uint32_t frame) const { return frame % kEvery == 0; }
	void Begin() { draws_.clear(); }
	void Note(const Draw& d) { draws_.push_back(d); }

	void End() {
		++passes_;
		for (std::size_t i = 0; i < draws_.size(); ++i) {
			const Draw& d = draws_[i];
			ClassSum& c = Class(d);
			++c.draws;
			bool data = true, programs = true, textures = true, alpha = true;
			std::uint32_t before = 0;
			std::size_t first = i;
			for (std::size_t k = 0; k < i; ++k) {
				const Draw& e = draws_[k];
				if (!SameData(d, e)) continue;
				data = false;
				programs = programs && !SamePrograms(d, e);
				alpha = alpha && !SameAlpha(d, e);
				if (SameTextures(d, e)) {
					if (textures) first = k;
					textures = false;
					++before;
				}
			}
			c.byData += data, c.byPrograms += programs, c.byTextures += textures, c.byAlpha += alpha;
			c.runs += i == 0 || !SameTextures(d, draws_[i - 1]);
			if (before + 1 > c.largest) c.largest = before + 1;
			if (first != i) NoteDifferences(c, d, draws_[first]);
		}
	}

	// One line a class: a census pass's means.
	std::size_t Classes() const { return sums_.size(); }
	int Format(std::size_t i, char* out, std::size_t size) const {
		const ClassSum& c = sums_[i];
		const double p = passes_ != 0 ? static_cast<double>(passes_) : 1.0;
		int at = std::snprintf(out, size,
		                       "Probe: direct draws - class %08X %s, %u passes; a pass %.0f draws; groups by data %.0f, and programs %.0f, and textures "
		                       "%.0f (runs in draw order %.0f, largest %u), and alpha reference %.0f; registers apart in a group (draws in 100), vertex:",
		                       static_cast<unsigned>(c.shaderClass), c.strips ? "strips" : "shapes", static_cast<unsigned>(passes_), c.draws / p, c.byData / p,
		                       c.byPrograms / p, c.byTextures / p, c.runs / p, static_cast<unsigned>(c.largest), c.byAlpha / p);
		const double members = static_cast<double>(c.draws - c.byTextures);
		at = List(c.vertexDiffers, kVertexRegisters, members, out, size, at);
		if (at > 0 && static_cast<std::size_t>(at) < size) at += std::snprintf(out + at, size - static_cast<std::size_t>(at), "; pixel:");
		return List(c.pixelDiffers, kPixelRegisters, members, out, size, at);
	}
	const ClassSum& Sum(std::size_t i) const { return sums_[i]; }
	void NextWindow() { sums_.clear(), passes_ = 0; }

private:
	ClassSum& Class(const Draw& d) {
		for (ClassSum& c : sums_) {
			if (c.shaderClass == d.shaderClass && c.strips == d.strips) return c;
		}
		sums_.emplace_back();
		sums_.back().shaderClass = d.shaderClass, sums_.back().strips = d.strips;
		return sums_.back();
	}
	static void NoteDifferences(ClassSum& c, const Draw& d, const Draw& first) {
		for (std::size_t r = 0; r < kVertexRegisters; ++r) c.vertexDiffers[r] += std::memcmp(d.vertex[r], first.vertex[r], 16) != 0;
		for (std::size_t r = 0; r < kPixelRegisters; ++r) c.pixelDiffers[r] += std::memcmp(d.pixel[r], first.pixel[r], 16) != 0;
	}
	static int List(const std::uint32_t* counts, std::size_t n, double members, char* out, std::size_t size, int at) {
		for (std::size_t r = 0; r < n && at > 0 && static_cast<std::size_t>(at) < size; ++r) {
			if (counts[r] == 0) continue;
			at += std::snprintf(out + at, size - static_cast<std::size_t>(at), " c%u %.0f", static_cast<unsigned>(r), 100.0 * counts[r] / members);
		}
		return at;
	}

	std::vector<Draw> draws_;
	std::vector<ClassSum> sums_;
	std::uint32_t passes_ = 0;
};

}  // namespace obng::plugin::direct_draw_census
