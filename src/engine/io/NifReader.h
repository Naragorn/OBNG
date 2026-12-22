#pragma once

// Oblivion Gamebryo files. Layouts follow niftools/nifxml, checked against
// PyFFI 2.2.3 and the game's own files. Unknown blocks cannot be skipped
// because this generation does not carry individual block sizes.
#include <bit>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
#include <vector>

namespace obng::engine::nif {
using Bytes = std::vector<std::uint8_t>;
using View = std::span<const std::uint8_t>;
using Text = std::string_view;
static_assert(std::endian::native == std::endian::little);
constexpr unsigned None = 0xffffffffu;
constexpr unsigned MaxFile = 32 * 1024 * 1024;

struct Rejected {
	const char* reason;
};
inline void Require(bool good, const char* why) {
	if (!good) throw Rejected{why};
}

struct Reader {
	View input;
	std::size_t pos = 0;
	unsigned count = 0;
	std::vector<std::size_t>* links = nullptr;
	std::size_t blockCountAt = 0, typeTableAt = 0;
	bool moving = false;  // Read skinned and animated models too. Without it they are refused.
	bool live = false;    // Something in this file is held and changed by the engine.

	View Take(std::size_t size) {
		Require(size <= input.size() - pos, "truncated");
		auto result = input.subspan(pos, size);
		pos += size;
		return result;
	}
	template <typename T> T Get() {
		T v;
		std::memcpy(&v, Take(sizeof(v)).data(), sizeof(v));
		return v;
	}
	unsigned Byte() { return Get<std::uint8_t>(); }
	unsigned Short() { return Get<std::uint16_t>(); }
	unsigned Word() { return Get<std::uint32_t>(); }
	bool Flag() {
		unsigned value = Byte();
		Require(value <= 1, "boolean");
		return value != 0;
	}
	Text String() {
		unsigned n = Word();
		Require(n <= 65536, "string");
		return Text(reinterpret_cast<const char*>(Take(n).data()), n);
	}
	unsigned Ref() {
		if (links) {
			Require(links->size() < 262144, "link-limit");
			links->push_back(pos);
		}
		unsigned index = Word();
		Require(index == None || index < count, "reference");
		return index;
	}
	std::vector<unsigned> Refs() {
		unsigned n = Word();
		Require(n <= 65536 && n <= (input.size() - pos) / 4, "reference-list");
		std::vector<unsigned> refs;
		refs.reserve(n);
		while (n--) refs.push_back(Ref());
		return refs;
	}
	void Array(unsigned width) {
		unsigned n = Word();
		Require(n <= (input.size() - pos) / width, "array");
		Take(n * width);
	}
};

struct Geometry {
	unsigned count = 0, triangles = 0;
	std::uint64_t flags = 0;
	std::size_t countAt = 0, indexAt = 0, trianglesAt = 0;
	std::vector<unsigned> widths;
	std::vector<View> streams;
	std::vector<std::uint16_t> indices;
	std::vector<unsigned> strips;
	View bounds;
	bool groups = false;
	void Stream(Reader& r, unsigned width) {
		widths.push_back(width);
		streams.push_back(r.Take(count * width));
	}
	// What every kind of geometry begins with; particles may have no vertices yet.
	void Base(Reader& r, bool drawn = false) {
		Require(!r.Word(), "group");
		countAt = r.pos;
		count = r.Short();
		flags = r.Short();
		const bool vertices = r.Flag();
		Require(!drawn || (count && vertices), "empty-mesh");
		if (vertices) Stream(r, 12);
		const unsigned channels = r.Short();
		// The engine uses the low six bits for UV sets. The NBT bits only
		// affect the length of a normal array when that array exists.
		Require((channels & 63) <= 8, "channels");
		flags |= channels << 16;
		if (r.Flag()) {
			Stream(r, 12);
			if (channels & 0xf000) {
				Stream(r, 12);
				Stream(r, 12);
			}
		}
		bounds = r.Take(16);
		if (r.Flag()) Stream(r, 16);
		for (unsigned i = 0; i < (channels & 63); ++i) Stream(r, 8);
		const auto consistency = r.Short();
		const bool still = consistency == 0x4000 || consistency == 0;
		Require(still || r.moving, "volatile");
		r.live |= !still;
		flags |= static_cast<std::uint64_t>(consistency) << 32;
		Require(r.Ref() == None, "additional");
	}
	void Read(Reader& r, bool isStrips) {
		Base(r, true);
		trianglesAt = r.pos;
		triangles = r.Short();
		unsigned points = 0;
		if (isStrips) {
			const auto n = r.Short();
			for (unsigned i = 0; i < n; ++i) {
				unsigned length = r.Short();
				Require(length >= 3, "strip-count");
				strips.push_back(length);
				points += length;
			}
			Require(points == triangles + 2 * n, "strip-count");
		} else {
			points = r.Word();
			Require(points == triangles * 3, "triangle-count");
		}
		Require(points && r.Flag(), "no-indices");
		indexAt = r.pos;
		const auto data = r.Take(points * 2);
		indices.resize(points);
		std::memcpy(indices.data(), data.data(), data.size());
		for (auto i : indices) Require(i < count, "index");
		if (!isStrips) {
			unsigned n = r.Short();
			groups = n != 0;
			while (n--) r.Take(r.Short() * 2);
		}
	}
};

struct Block {
	Text type, name;
	std::size_t start = 0, end = 0, childrenAt = 0;
	View transform, extra;
	std::vector<unsigned> props, children, extras;
	unsigned data = None, flags = 0, collision = None, skin = None;
	bool mesh = false;
	Geometry geo;
};

inline std::vector<Block> Header(Reader& r) {
	Require(r.input.size() <= MaxFile, "size");
	constexpr Text prefix = "Gamebryo File Format, Version 20.0.0.";
	Require(!std::memcmp(r.Take(prefix.size()).data(), prefix.data(), prefix.size()), "signature");
	const auto digit = r.Byte();
	Require((digit == '4' || digit == '5') && r.Byte() == '\n' && r.Word() == 0x14000000u + digit - '0', "version");
	Require(r.Byte() == 1, "endian");
	const auto user = r.Word();
	r.blockCountAt = r.pos;
	r.count = r.Word();
	Require((user == 10 || user == 11) && r.Word() == 11, "user-version");
	Require(r.count && r.count <= 16384, "block-limit");
	for (int i = 0; i < 3; ++i) r.Take(r.Byte());
	const auto nt = r.Short();
	Require(nt && nt <= 512, "type-limit");
	std::vector<Text> types(nt);
	for (auto& type : types) type = r.String();
	r.typeTableAt = r.pos;
	std::vector<Block> blocks(r.count);
	for (auto& b : blocks) {
		const auto index = r.Short();
		Require(index < nt, "type-index");
		b.type = types[index];
	}
	Require(!r.Word(), "object-groups");
	return blocks;
}

inline void Net(Reader& r, Block& b) {
	b.name = r.String();
	b.extras = r.Refs();
	Require(r.Ref() == None || r.moving, "controller");
}

// What every object with a place in the scene begins with.
inline void Placed(Reader& r, Block& b) {
	Net(r, b);
	b.flags = r.Short();
	b.transform = r.Take(52);
	b.props = r.Refs();
	b.collision = r.Ref();
}

inline void Object(Reader& r, Block& b) {
	Placed(r, b);
	if (b.type == "NiNode") {
		b.childrenAt = r.pos;
		b.children = r.Refs();
		const bool lit = !r.Refs().empty();
		Require(!lit || r.moving, "effects");
		r.live |= lit;
	} else {
		b.mesh = true;
		b.data = r.Ref();
		b.skin = r.Ref();
		Require(b.data != None && (r.moving || b.skin == None) && !r.Flag(), "skin-or-shader");
	}
}

inline void Property(Reader& r, Block& b) {
	Net(r, b);
	const Text t = b.type;
	if (t == "NiMaterialProperty") r.Take(56);
	else if (t == "NiAlphaProperty") r.Take(3);
	else if (t == "NiVertexColorProperty") r.Take(10);
	else if (t == "NiSpecularProperty" || t == "NiWireframeProperty") r.Take(2);
	else if (t == "NiStencilProperty") r.Take(29);
	else if (t == "NiZBufferProperty") r.Take(6);
	else if (t == "NiFogProperty") r.Take(18);
	else if (t == "NiDitherProperty") r.Take(2);
	else if (t == "NiSourceTexture") {
		Require(r.Flag(), "embedded-texture");
		r.String();
		r.Ref();
		r.Take(14);
	} else if (t == "NiTexturingProperty") {
		r.Word();
		unsigned n = r.Word();
		Require(n >= 5 && n <= 10, "texture-slots");
		for (unsigned i = 0; i < n; ++i) {
			if (!r.Flag()) continue;
			r.Ref();
			r.Take(12);
			if (r.Flag()) r.Take(32);
			if (i == 5) r.Take(24);
		}
		Require(!r.Word(), "shader-texture");
	} else throw Rejected{"unsupported-property"};
}

inline void Physics(Reader& r, Block& b) {
	const auto t = b.type;
	if (t == "bhkCollisionObject") { r.Ref(); r.Short(); b.data = r.Ref(); }
	else if (t == "bhkRigidBody" || t == "bhkRigidBodyT") {
		b.data = r.Ref();
		r.Take(208);
		b.flags = r.Byte();
		r.Take(15);
		b.children = r.Refs();
		r.Word();
	} else if (t == "bhkMoppBvTreeShape") {
		b.data = r.Ref();
		r.Take(16);
		unsigned n = r.Word();
		r.Take(16);
		r.Take(n);
	} else if (t == "bhkPackedNiTriStripsShape") {
		r.Take(r.Short() * 12);
		r.Take(52);
		b.data = r.Ref();
	} else if (t == "hkPackedNiTriStripsData") {
		r.Array(20); r.Array(12);
	} else if (t == "bhkNiTriStripsShape") {
		r.Take(48);
		b.children = r.Refs();
		r.Array(4);
	} else if (t == "bhkBoxShape") r.Take(32);
	else if (t == "bhkSphereShape") r.Take(8);
	else if (t == "bhkCapsuleShape") r.Take(48);
	else if (t == "bhkConvexVerticesShape") { r.Take(32); r.Array(16); r.Array(16); }
	else if (t == "bhkConvexTransformShape" || t == "bhkTransformShape") { b.data = r.Ref(); r.Take(80); }
	else if (t == "bhkListShape") { b.children = r.Refs(); r.Take(28); r.Array(4); }
	else if (t == "bhkLimitedHingeConstraint" || t == "bhkRagdollConstraint") {
		b.children = r.Refs();
		r.Take(4 + (t == "bhkRagdollConstraint" ? 120 : 124));
	} else throw Rejected{"unsupported-physics"};
}

// One drawn part of a skinned shape: its bones, its vertices and their weights.
inline void SkinPart(Reader& r) {
	const auto vertices = r.Short(), triangles = r.Short(), bones = r.Short(), strips = r.Short(), each = r.Short();
	Require(each <= 8, "skin-part");
	r.Take(2 * bones);
	if (r.Flag()) r.Take(2 * vertices);
	if (r.Flag()) r.Take(4 * vertices * each);
	unsigned points = strips ? 0 : 3 * triangles;
	for (unsigned i = 0; i < strips; ++i) points += r.Short();
	if (r.Flag()) r.Take(2 * points);
	if (r.Flag()) r.Take(vertices * each);
}

// NiSkinInstance: data = its NiSkinData, collision = its parts, children = the bones.
inline void Skin(Reader& r, Block& b) {
	if (b.type == "NiSkinInstance") {
		b.data = r.Ref();
		b.collision = r.Ref();
		r.Ref();
		b.children = r.Refs();
	} else if (b.type == "NiSkinData") {
		r.Take(52);
		const auto bones = r.Word();
		Require(bones <= 4096, "skin-data");
		const bool weights = r.Flag();
		for (unsigned i = 0; i < bones; ++i) {
			r.Take(68);
			const auto n = r.Short();
			if (weights) r.Take(6 * n);
		}
	} else if (b.type == "NiSkinPartition") {
		b.flags = r.Word();
		Require(b.flags <= 4096, "skin-part");
		for (unsigned i = 0; i < b.flags; ++i) SkinPart(r);
	} else throw Rejected{"unsupported-block"};
}

inline void ReadBlock(Reader& r, Block& b) {
	b.start = r.pos;
	auto t = b.type;
	if (t == "NiNode" || t == "NiTriStrips" || t == "NiTriShape") Object(r, b);
	else if (t == "NiTriShapeData" || t == "NiTriStripsData") b.geo.Read(r, t == "NiTriStripsData");
	else if (t == "NiBinaryExtraData") { b.name = r.String(); b.extra = r.Take(r.Word()); }
	else if (t == "NiStringExtraData") { b.name = r.String(); r.String(); }
	else if (t == "BSXFlags" || t == "NiIntegerExtraData") { b.name = r.String(); b.flags = r.Word(); }
	else if (t == "BSFurnitureMarker") { b.name = r.String(); r.Array(16); }
	else if (t == "BSBound") { b.name = r.String(); r.Take(24); }
	else if (t.starts_with("NiSkin")) Skin(r, b);
	else if (t.ends_with("Property") || t == "NiSourceTexture") Property(r, b);
	else if (t.starts_with("bhk") || t.starts_with("hk")) Physics(r, b);
	else throw Rejected{"unsupported-block"};
	b.end = r.pos;
}
}  // namespace obng::engine::nif
