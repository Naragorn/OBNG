#pragma once
// [Probe] DrawKindCensus=1: what an eye pass draws, by kind - for choosing between precombined statics and an own
// draw loop (knowledge/culling-and-draw-setup.md, "What is left on the draw side", 2026-11-30).
//
// One frame in kEvery, every eye draw of OBNG's draw routes (RouteDrawPrimitive and RouteDrawSkinned) is noted with
// the geometry, its model data, whether it is skinned, its shader's class (the vtable of the shader at NiGeometry
// +0xBC), its texturing property (property state slot 6) and its world translation. Counted a census frame:
//   - skinned (actors, creatures, their worn parts), and of the rest those that moved since the last census frame;
//   - the still, unskinned draws ("statics" here: buildings, clutter at rest, land, trees, water alike), how many
//     distinct meshes they use and how many distinct (shader class, base texture) pairs - the second is the least
//     number of draws precombining could leave if every pair became one draw (the lights left aside); the base texture
//     is the texturing property's first map's texture (tes4decomp NiTexturingProperty: m_kMaps at +0x1C, a NiTArray
//     whose base pointer is at +0x20; Map::m_spTexture at +0x08), and the still draws without a texturing property
//     are counted apart (2026-11-30: keyed by the property's pointer, 830 meshes showed 35 keys - not believable);
//     Two finer keys, closer to what a real precombine could merge (2026-11-30): the pair within one exterior cell
//     (the draw's translation on the 4096-unit grid), and that within one set of lights (the shader property's light
//     list, order-free);
//   - the draws by shader class, the eight commonest.
// Plain values only; 64-bit clean (every handle a std::uint32_t).

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::plugin::draw_kind_census {

constexpr std::uint32_t kEvery = 30;  // census frames: one in 30 (a third of a second at 90 Hz)
constexpr std::size_t kTable = 8192;  // open addressing, a power of two; more than an eye pass's draws
constexpr std::size_t kClasses = 32;
constexpr float kStill = 0.5f;  // units: a translation that moved less since the last census frame is still

struct Draw {
	std::uint32_t geometry = 0;
	std::uint32_t data = 0;
	std::uint32_t shaderClass = 0;
	std::uint32_t texture = 0;  // the base texture, 0 when the geometry has no texturing property or map
	bool hasTexturing = false;
	std::uint32_t texturingClass = 0;  // the vtable of what slot 6 holds (a check of the slot)
	std::uint32_t lights = 0;          // an order-free hash of the shader property's lights, 0 when none or not read
	bool skinned = false;
	float x = 0.0f, y = 0.0f, z = 0.0f;
};

struct Frame {
	std::uint32_t draws = 0, skinned = 0, moved = 0, still = 0, stillMeshes = 0, stillPairs = 0, firstSeen = 0, stillUntextured = 0, stillTextures = 0, stillCellPairs = 0, stillCellLightPairs = 0, stillMeshLights = 0;
};

struct ClassCount {
	std::uint32_t vtable = 0, draws = 0;
};

inline std::uint32_t Mix(std::uint32_t a, std::uint32_t b) {
	std::uint32_t h = a * 2654435761u ^ (b + 0x9E3779B9u + (a << 6) + (a >> 2));
	return h ^ (h >> 15);
}

constexpr float kCell = 4096.0f;  // an exterior cell's side in units

// The exterior cell a point lies in, as one key (floor on the grid; the coordinates fit 16 bits each in Tamriel).
inline std::uint32_t CellOf(float x, float y) {
	const int cx = static_cast<int>(x >= 0.0f ? x / kCell : x / kCell - 1.0f);
	const int cy = static_cast<int>(y >= 0.0f ? y / kCell : y / kCell - 1.0f);
	return (static_cast<std::uint32_t>(cx) & 0xFFFFu) << 16 | (static_cast<std::uint32_t>(cy) & 0xFFFFu);
}

// A set of 32-bit keys (0 is never a key here: the caller's keys are pointers or mixes of them, offset by one).
class KeySet {
public:
	void Clear() {
		for (auto& k : keys_) k = 0;
		size_ = 0;
	}
	// True when the key is new.
	bool Add(std::uint32_t key) {
		key |= 1u;
		for (std::size_t i = Mix(key, 0) & (kTable - 1), n = 0; n < kTable; i = (i + 1) & (kTable - 1), ++n) {
			if (keys_[i] == key) return false;
			if (keys_[i] == 0) {
				if (size_ >= kTable / 2) return false;  // full enough: counted as seen
				keys_[i] = key;
				++size_;
				return true;
			}
		}
		return false;
	}
	std::size_t Size() const { return size_; }

private:
	std::uint32_t keys_[kTable] = {};
	std::size_t size_ = 0;
};

// The geometries' translations at the last census frame, and this one's.
class Places {
public:
	// The translation the geometry had at the last census frame; false when it was not seen then.
	bool Before(std::uint32_t geometry, float* x, float* y, float* z) const {
		const std::size_t i = Find(old_, geometry);
		if (i == kTable) return false;
		*x = old_[i].x, *y = old_[i].y, *z = old_[i].z;
		return true;
	}
	void Note(std::uint32_t geometry, float x, float y, float z) {
		for (std::size_t i = Mix(geometry, 1) & (kTable - 1), n = 0; n < kTable; i = (i + 1) & (kTable - 1), ++n) {
			if (now_[i].geometry == geometry || now_[i].geometry == 0) {
				now_[i] = {geometry, x, y, z};
				return;
			}
		}
	}
	void Turn() {  // this census frame becomes the last
		for (std::size_t i = 0; i < kTable; ++i) {
			old_[i] = now_[i];
			now_[i] = {};
		}
	}

private:
	struct Entry {
		std::uint32_t geometry = 0;
		float x = 0.0f, y = 0.0f, z = 0.0f;
	};
	static std::size_t Find(const Entry* table, std::uint32_t geometry) {
		for (std::size_t i = Mix(geometry, 1) & (kTable - 1), n = 0; n < kTable; i = (i + 1) & (kTable - 1), ++n) {
			if (table[i].geometry == geometry) return i;
			if (table[i].geometry == 0) return kTable;
		}
		return kTable;
	}
	Entry old_[kTable] = {};
	Entry now_[kTable] = {};
};

class Census {
public:
	bool Due(std::uint32_t frame) const { return frame % kEvery == 0; }

	void Begin() {
		frame_ = {};
		meshes_.Clear();
		pairs_.Clear();
		textures_.Clear();
		cellPairs_.Clear();
		cellLightPairs_.Clear();
		meshLights_.Clear();
		for (auto& c : classes_) c = {};
	}

	void Note(const Draw& d) {
		++frame_.draws;
		AddClass(d.shaderClass);
		if (d.texturingClass != 0) AddTo(slotClasses_, d.texturingClass, 1);
		float x, y, z;
		const bool seen = places_.Before(d.geometry, &x, &y, &z);
		places_.Note(d.geometry, d.x, d.y, d.z);
		if (d.skinned) {
			++frame_.skinned;
			return;
		}
		if (!seen) {
			++frame_.firstSeen;  // not counted as still or moved
			return;
		}
		const float dx = d.x - x, dy = d.y - y, dz = d.z - z;
		if (dx * dx + dy * dy + dz * dz > kStill * kStill) {
			++frame_.moved;
			return;
		}
		++frame_.still;
		frame_.stillMeshes += meshes_.Add(d.data) ? 1u : 0u;
		frame_.stillPairs += pairs_.Add(Mix(d.shaderClass, d.texture)) ? 1u : 0u;
		frame_.stillUntextured += d.hasTexturing ? 0u : 1u;
		frame_.stillTextures += d.texture != 0 && textures_.Add(d.texture) ? 1u : 0u;
		const std::uint32_t cellPair = Mix(Mix(d.shaderClass, d.texture), CellOf(d.x, d.y));
		frame_.stillCellPairs += cellPairs_.Add(cellPair) ? 1u : 0u;
		frame_.stillCellLightPairs += cellLightPairs_.Add(Mix(cellPair, d.lights)) ? 1u : 0u;
		// What an instanced draw whose copies share the leader's lights could group (knowledge/draw-instancing.md).
		frame_.stillMeshLights += meshLights_.Add(Mix(Mix(Mix(d.data, d.shaderClass), d.texture), d.lights)) ? 1u : 0u;
	}

	// The census frame is over: its counts go into the window's sums.
	void End() {
		places_.Turn();
		sum_.draws += frame_.draws, sum_.skinned += frame_.skinned, sum_.moved += frame_.moved, sum_.still += frame_.still;
		sum_.stillMeshes += frame_.stillMeshes, sum_.stillPairs += frame_.stillPairs, sum_.firstSeen += frame_.firstSeen;
		sum_.stillUntextured += frame_.stillUntextured, sum_.stillTextures += frame_.stillTextures;
		sum_.stillCellPairs += frame_.stillCellPairs, sum_.stillCellLightPairs += frame_.stillCellLightPairs;
		sum_.stillMeshLights += frame_.stillMeshLights;
		++frames_;
		for (const auto& c : classes_) {
			if (c.vtable != 0) AddTo(windowClasses_, c.vtable, c.draws);
		}
		for (auto& c : slotClasses_) {
			if (c.vtable != 0) AddTo(windowSlotClasses_, c.vtable, c.draws);
			c = {};
		}
	}

	// The window's line: a census frame's mean.
	int Format(char* out, std::size_t size) const {
		const double f = frames_ != 0 ? static_cast<double>(frames_) : 1.0;
		int at = std::snprintf(out, size,
		                       "Probe: draw kinds - %u census frames; a frame %.0f eye draws: %.0f skinned, %.0f moved, %.0f still (%.0f "
		                       "meshes, %.0f base textures, %.0f shader-texture pairs, %.0f within a cell, %.0f within a cell and a light set, %.0f by mesh under one light set, %.0f "
		                       "without a texturing property), %.0f first seen; by shader class:",
		                       static_cast<unsigned>(frames_), sum_.draws / f, sum_.skinned / f, sum_.moved / f, sum_.still / f, sum_.stillMeshes / f,
		                       sum_.stillTextures / f, sum_.stillPairs / f, sum_.stillCellPairs / f, sum_.stillCellLightPairs / f, sum_.stillMeshLights / f, sum_.stillUntextured / f,
		                       sum_.firstSeen / f);
		at = Top(windowClasses_, f, out, size, at);
		if (at > 0 && static_cast<std::size_t>(at) < size) at += std::snprintf(out + at, size - static_cast<std::size_t>(at), " slot 6 holds:");
		return Top(windowSlotClasses_, f, out, size, at);
	}

	void NextWindow() {
		sum_ = {};
		frames_ = 0;
		for (auto& c : windowClasses_) c = {};
		for (auto& c : windowSlotClasses_) c = {};
	}

	const Frame& LastFrame() const { return frame_; }

private:
	// The eight commonest classes of a table, " vtable draws-a-frame;" each, appended at `at`.
	static int Top(const ClassCount* table, double f, char* out, std::size_t size, int at) {
		ClassCount top[kClasses];
		for (std::size_t i = 0; i < kClasses; ++i) top[i] = table[i];
		for (std::size_t n = 0; n < 8 && at > 0 && static_cast<std::size_t>(at) < size; ++n) {
			std::size_t best = kClasses;
			for (std::size_t i = 0; i < kClasses; ++i) {
				if (top[i].vtable != 0 && (best == kClasses || top[i].draws > top[best].draws)) best = i;
			}
			if (best == kClasses) break;
			at += std::snprintf(out + at, size - static_cast<std::size_t>(at), " %08X %.0f;", static_cast<unsigned>(top[best].vtable), top[best].draws / f);
			top[best] = {};
		}
		return at;
	}
	static void AddTo(ClassCount* table, std::uint32_t vtable, std::uint32_t draws) {
		for (std::size_t i = 0; i < kClasses; ++i) {
			if (table[i].vtable == vtable || table[i].vtable == 0) {
				table[i].vtable = vtable;
				table[i].draws += draws;
				return;
			}
		}
	}
	void AddClass(std::uint32_t vtable) { AddTo(classes_, vtable, 1); }

	Frame frame_;
	Frame sum_;
	std::uint32_t frames_ = 0;
	KeySet meshes_;
	KeySet pairs_;
	KeySet textures_;
	KeySet cellPairs_;
	KeySet cellLightPairs_;
	KeySet meshLights_;
	Places places_;
	ClassCount classes_[kClasses] = {};
	ClassCount windowClasses_[kClasses] = {};
	ClassCount slotClasses_[kClasses] = {};
	ClassCount windowSlotClasses_[kClasses] = {};
};

}  // namespace obng::plugin::draw_kind_census
