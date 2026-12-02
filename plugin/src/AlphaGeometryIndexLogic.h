#pragma once
// [Route] AlphaGeometryIndex (AlphaGeometryIndex.cpp): BSShaderAccumulator::RenderAlphaGeometry 0x007ACF40 without its
// search of n x m. For every sorted blended geometry (back to front) the original walks the whole particle pass list
// (accumulator +0x21C0, its head +0x21C4) from its head for the first pass whose geometry is the item, draws it,
// removes it and stops (read in the instructions 0x007AD041 - 0x007AD0FA). In Anvil's harbour with the crowd of
// Oblivion Walkers that walk is 77 % of the function's cycles, 2.6 ms a frame in the heavy headings (perf, run
// obng-profile-anvil-harbour/20261202-124406). The rebuild indexes the list by geometry once a call, in the list's
// order, and takes the first of an item's passes from its bucket: the same pass, the same order (class A).
//
// The decisions of the function's body are here too, so that each path is tested apart from the game:
// whether a fade group goes before the item, what the item's draw is, which constants a pass enables.
//
// 64-bit clean: nodes and geometries are 32-bit handles.
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::plugin::alpha_geometry_index {

enum class Mode : std::uint8_t {
	kOff = 0,
	kVerify = 1,   // both searches every item; the walk's pass is drawn, a different index answer counted
	kIndexed = 2,  // the index's pass is drawn
};

// A fade group is drawn before the item while its depth is greater than the item's (0x007ACF98 - 0x007ACFAB:
// fcompp with the item's depth on top, skipped when not less - NaN skips too).
inline bool FadeGoesFirst(float fadeDepth, float itemDepth) {
	return fadeDepth > itemDepth;
}

enum class ItemPath : std::uint8_t {
	kImmediate,        // no shade property and the accumulator's render-effects byte (+0x21E3) set, or a typeless one outside mode 6
	kNothing,          // no shade property, the byte clear; or a typeless one in render mode 6
	kPass,             // its first pass in the particle pass list, if it has one
};

// The item's path (0x007ACFFE - 0x007AD03C, 0x007AD104 - 0x007AD11C). A shade property of type -1 makes the
// original take the same item again forever (it jumps back with the item unchanged): it never happens in a game
// that runs; the rebuild draws it once and goes on, and counts it.
inline ItemPath PathOf(bool hasProperty, bool renderEffects, int propertyType, std::uint16_t renderMode) {
	if (!hasProperty) {
		return renderEffects ? ItemPath::kImmediate : ItemPath::kNothing;
	}
	if (propertyType == -1) {
		return renderMode == 6 ? ItemPath::kNothing : ItemPath::kImmediate;
	}
	return ItemPath::kPass;
}

enum class Constants : std::uint8_t { kNone, kShadowLight, kLighting30 };

// What the pass's shader enables before the draw (0x007AD070 - 0x007AD0D3): ShadowLightShader's 0x007D1320 for the
// types 1 - 5, Lighting30Shader's 0x007FD260 for 0x1B, nothing for the others or without a shader.
inline Constants ConstantsOf(bool hasShader, int shaderType) {
	if (!hasShader) {
		return Constants::kNone;
	}
	if (shaderType >= 1 && shaderType <= 5) {
		return Constants::kShadowLight;
	}
	return shaderType == 0x1B ? Constants::kLighting30 : Constants::kNone;
}

// The particle pass list's nodes by geometry, each geometry's in the list's order. Built once a call; Take hands out
// and forgets the first left of a geometry - the walk's answer while nothing else changes the list.
class PassIndex {
public:
	static constexpr std::uint32_t kMaxNodes = 8192;
	static constexpr std::uint32_t kSlots = 2 * kMaxNodes;  // a power of two
	static constexpr std::uint32_t kNone = 0xFFFFFFFFu;

	void Clear() {
		++generation_;
		count_ = 0;
	}

	// False when the list is longer than kMaxNodes: the caller walks instead (nothing kept).
	bool Add(std::uint32_t node, std::uint32_t geometry) {
		if (count_ >= kMaxNodes) {
			return false;
		}
		const std::uint32_t at = count_++;
		node_[at] = node;
		next_[at] = kNone;
		std::uint32_t slot = Find(geometry);
		if (slotGeneration_[slot] != generation_) {
			slotGeneration_[slot] = generation_;
			slotGeometry_[slot] = geometry;
			first_[slot] = at;
			last_[slot] = at;
			return true;
		}
		next_[last_[slot]] = at;
		last_[slot] = at;
		return true;
	}

	// The first node left of the geometry, taken out; 0 when it has none.
	std::uint32_t Take(std::uint32_t geometry) {
		const std::uint32_t slot = Find(geometry);
		if (slotGeneration_[slot] != generation_ || first_[slot] == kNone) {
			return 0;
		}
		const std::uint32_t at = first_[slot];
		first_[slot] = next_[at];
		return node_[at];
	}

	std::uint32_t Count() const { return count_; }

private:
	static std::uint32_t Hash(std::uint32_t g) { return (g * 2654435761u) >> 18; }  // 14 bits: kSlots

	std::uint32_t Find(std::uint32_t geometry) const {
		std::uint32_t slot = Hash(geometry) & (kSlots - 1);
		while (slotGeneration_[slot] == generation_ && slotGeometry_[slot] != geometry) {
			slot = (slot + 1) & (kSlots - 1);
		}
		return slot;
	}

	std::uint32_t generation_ = 1;
	std::uint32_t count_ = 0;
	std::uint32_t node_[kMaxNodes] = {};
	std::uint32_t next_[kMaxNodes] = {};
	std::uint32_t slotGeneration_[kSlots] = {};
	std::uint32_t slotGeometry_[kSlots] = {};
	std::uint32_t first_[kSlots] = {};
	std::uint32_t last_[kSlots] = {};
};
static_assert(PassIndex::kSlots == (1u << 14), "the hash gives 14 bits");

struct Counts {
	std::uint64_t calls = 0;
	std::uint64_t items = 0;
	std::uint64_t listNodes = 0;    // the particle pass list's length at the calls' start, summed
	std::uint64_t walkSteps = 0;    // the nodes the walk visited (mode 1, and the fallbacks)
	std::uint64_t passesDrawn = 0;
	std::uint64_t mismatches = 0;   // mode 1: the index named another node than the walk
	std::uint64_t fallbacks = 0;    // calls walked: the list over kMaxNodes, or changed by something else during the call
	std::uint64_t typeless = 0;     // items the original would have taken again for ever
	std::uint64_t ticks[2] = {};    // the calls' time, [0] the original's (alternation), [1] the rebuild's
	std::uint64_t timedCalls[2] = {};
	std::uint64_t frames = 0;
	// The calls with more than kHeavyPasses particle passes listed (the crowd's frames), timed apart.
	std::uint64_t heavyTicks[2] = {};
	std::uint64_t heavyCalls[2] = {};
};

constexpr std::uint32_t kHeavyPasses = 100;

// Which of the two runs a call (alternation by frame: [Route] AlphaGeometryIndexAlternate=2): the original in odd frames.
inline bool OriginalThisFrame(std::uint32_t alternate, bool windowOriginal, std::uint64_t frame) {
	return alternate == 2 ? (frame & 1u) != 0 : alternate == 1 && windowOriginal;
}

inline int FormatSummary(const Counts& c, Mode mode, bool originalThisWindow, double ticksPerMs, char* out, std::size_t size) {
	const double frames = c.frames != 0 ? static_cast<double>(c.frames) : 1.0;
	const double calls = c.calls != 0 ? static_cast<double>(c.calls) : 1.0;
	const auto ms = [&](int k) { return c.timedCalls[k] != 0 && ticksPerMs > 0.0 ? static_cast<double>(c.ticks[k]) / ticksPerMs / frames : 0.0; };
	const auto heavyUs = [&](int k) { return c.heavyCalls[k] != 0 && ticksPerMs > 0.0 ? 1000.0 * static_cast<double>(c.heavyTicks[k]) / ticksPerMs / static_cast<double>(c.heavyCalls[k]) : 0.0; };
	return std::snprintf(out, size,
	                     "Route: alpha geometry index (%s%s) - %llu frames, %.1f calls a frame; a call: %.1f items, %.1f particle passes listed, %.1f "
	                     "drawn, %.1f walk steps; mismatches %llu, fallbacks %llu, typeless items %llu; ms a frame: original %.3f, rebuilt %.3f; calls over %u passes: "
	                     "original %llu at %.1f us, rebuilt %llu at %.1f us",
	                     mode == Mode::kVerify ? "verify" : mode == Mode::kIndexed ? "indexed" : "off", originalThisWindow ? ", the original in this window" : "",
	                     static_cast<unsigned long long>(c.frames), static_cast<double>(c.calls) / frames, static_cast<double>(c.items) / calls,
	                     static_cast<double>(c.listNodes) / calls, static_cast<double>(c.passesDrawn) / calls, static_cast<double>(c.walkSteps) / calls,
	                     static_cast<unsigned long long>(c.mismatches), static_cast<unsigned long long>(c.fallbacks), static_cast<unsigned long long>(c.typeless),
	                     ms(0), ms(1), kHeavyPasses, static_cast<unsigned long long>(c.heavyCalls[0]), heavyUs(0), static_cast<unsigned long long>(c.heavyCalls[1]), heavyUs(1));
}

}  // namespace obng::plugin::alpha_geometry_index
