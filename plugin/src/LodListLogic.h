#pragma once

// [Route] LodLists (plugin/src/LodLists.cpp): which placed objects the distant view shows, worked out from the
// load order itself instead of read from files a generator left in Data\DistantLOD (knowledge/distant-view.md).
//
// The rules are those of the generators players run (TES4LODGen; read in slowLODGen 1.3's source, without its
// mesh merge), checked against the 11139 files such a run left in Nadi's game - every one equal, bit for bit:
// - a base object (STAT, ACTI) counts when Meshes\<model with .nif -> _far.nif> exists, a TREE when
//   Textures\Trees\Billboards\<model with .spt -> .dds> exists; a later plugin's record replaces an earlier one's;
// - a reference counts when its last record in the load order lies in a worldspace, is not deleted, disabled or
//   ignored, and is not "enabled opposite to the player". A later record replaces an earlier one even when it is
//   empty (a deleted override has no fields) or lies in an interior;
// - its cell is its position over 4096, floored; a row is the position rounded to whole units plus 0.5 (z plus
//   0.970703125 - the fraction is where the game keeps a ground normal), the angles brought into [0, 2 pi), and the
//   scale times 100 plus 0.97;
// - a file lists the base objects by form id, each with its rows in the references' form id order.
//
// Everything here is free of Windows and of the game: plugin images go in as bytes, answers come out as values.

#include "InflateLogic.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace obng::plugin::lod_lists {

constexpr std::uint32_t kFlagEsm = 0x00000001;
constexpr std::uint32_t kFlagDeleted = 0x00000020;
constexpr std::uint32_t kFlagDisabled = 0x00000800;
constexpr std::uint32_t kFlagIgnored = 0x00001000;
constexpr std::uint32_t kFlagCompressed = 0x00040000;
constexpr std::uint32_t kPlayerRef = 0x00000014;
constexpr std::uint32_t kHeaderSize = 20;  // a record's and a group's header alike

inline std::uint32_t U32(const std::uint8_t* at) {
	std::uint32_t value;
	std::memcpy(&value, at, 4);
	return value;
}

inline float F32(const std::uint8_t* at) {
	float value;
	std::memcpy(&value, at, 4);
	return value;
}

inline std::uint32_t Tag(const char* four) {
	return U32(reinterpret_cast<const std::uint8_t*>(four));
}

inline std::string Lower(std::string_view text) {
	std::string out(text);
	for (char& c : out) {
		if (c >= 'A' && c <= 'Z') {
			c = static_cast<char>(c + ('a' - 'A'));
		}
	}
	return out;
}

// A subrecord's bytes by its tag, the first of its kind; null when the record has none. `size` is the record's
// field size.
inline const std::uint8_t* Field(const std::uint8_t* fields, std::uint32_t size, std::uint32_t tag, std::uint32_t& length) {
	std::uint32_t at = 0;
	while (at + 6 <= size) {
		const std::uint32_t fieldTag = U32(fields + at);
		std::uint16_t fieldSize;
		std::memcpy(&fieldSize, fields + at + 4, 2);
		at += 6;
		if (at + fieldSize > size) {
			return nullptr;
		}
		if (fieldTag == tag) {
			length = fieldSize;
			return fields + at;
		}
		at += fieldSize;
	}
	return nullptr;
}

inline std::string FieldText(const std::uint8_t* fields, std::uint32_t size, std::uint32_t tag) {
	std::uint32_t length = 0;
	const std::uint8_t* text = Field(fields, size, tag, length);
	if (text == nullptr) {
		return {};
	}
	const void* end = std::memchr(text, 0, length);
	return std::string(reinterpret_cast<const char*>(text), end != nullptr ? static_cast<const std::uint8_t*>(end) - text : length);
}

struct Header {
	bool esm = false;
	bool valid = false;
	std::vector<std::string> masters;  // as written, in the file's order
	std::uint32_t bodyStart = 0;       // where the groups begin
};

// A plugin's first record: whether it is a master file and which masters it names.
inline Header ReadHeader(const std::uint8_t* data, std::size_t size) {
	Header header;
	if (size < kHeaderSize || U32(data) != Tag("TES4")) {
		return header;
	}
	const std::uint32_t fields = U32(data + 4);
	if (kHeaderSize + static_cast<std::size_t>(fields) > size) {
		return header;
	}
	header.esm = (U32(data + 8) & kFlagEsm) != 0;
	header.bodyStart = kHeaderSize + fields;
	std::uint32_t at = 0;
	while (at + 6 <= fields) {
		std::uint16_t fieldSize;
		std::memcpy(&fieldSize, data + kHeaderSize + at + 4, 2);
		if (at + 6 + fieldSize > fields) {
			break;
		}
		if (U32(data + kHeaderSize + at) == Tag("MAST")) {
			const char* name = reinterpret_cast<const char*>(data + kHeaderSize + at + 6);
			header.masters.emplace_back(name, strnlen(name, fieldSize));
		}
		at += 6 + fieldSize;
	}
	header.valid = true;
	return header;
}

// The table that turns a file's own form id index into the load order's: one entry a master, then the file itself.
// False when a master is not in the load order. `order` holds the load order's names in lower case.
inline bool IndexTable(const Header& header, const std::vector<std::string>& order, std::size_t self, std::vector<std::uint8_t>& table) {
	table.clear();
	for (const std::string& master : header.masters) {
		const auto found = std::find(order.begin(), order.end(), Lower(master));
		if (found == order.end()) {
			return false;
		}
		table.push_back(static_cast<std::uint8_t>(found - order.begin()));
	}
	table.push_back(static_cast<std::uint8_t>(self));
	return true;
}

inline std::uint32_t Remap(std::uint32_t formId, const std::vector<std::uint8_t>& table) {
	const std::uint32_t index = std::min<std::uint32_t>(formId >> 24, static_cast<std::uint32_t>(table.size()) - 1);
	return (static_cast<std::uint32_t>(table[index]) << 24) | (formId & 0x00FFFFFF);
}

enum class BaseKind : std::uint8_t { kStatic, kActivator, kTree };

struct Reference {
	std::uint32_t formId = 0;
	std::uint32_t world = 0;  // 0: not in a worldspace
	std::uint32_t flags = 0;
	std::uint32_t base = 0;
	float place[6] = {};      // position, then angles
	float scale = 0.0f;
	bool hasScale = false;
	bool hasPlace = false;    // false: a record without NAME and DATA (it still replaces an earlier one)
	std::uint32_t enableParent = 0;
	std::uint32_t enableFlags = 0;
	bool hasEnableParent = false;
};

// What a walk over one plugin hands out. All form ids are the load order's.
struct Sink {
	virtual ~Sink() = default;
	virtual void Base(std::uint32_t formId, BaseKind kind, const std::string& model) = 0;
	virtual void World(std::uint32_t formId, const std::string& editorId, bool hasParent) = 0;
	virtual void Ref(const Reference& reference) = 0;
	// Whether this pass reads the references, or else the base objects and worldspaces; the others are stepped over.
	virtual bool ReadsReferences() const = 0;
};

struct WalkCounts {
	std::uint32_t records = 0;
	std::uint32_t packedRead = 0;        // records whose fields are compressed, unpacked and read
	std::uint32_t packedUnreadable = 0;  // the same, but broken: left out, as the game gives them up too
	bool truncated = false;               // a size ran past the file's end
};

namespace detail {

inline Reference ReadReference(const std::uint8_t* record, const std::uint8_t* fields, std::uint32_t size, std::uint32_t world, const std::vector<std::uint8_t>& table) {
	Reference reference;
	reference.formId = Remap(U32(record + 12), table);
	reference.world = world;
	reference.flags = U32(record + 8);
	std::uint32_t length = 0;
	const std::uint8_t* name = Field(fields, size, Tag("NAME"), length);
	const std::uint32_t nameLength = length;
	const std::uint8_t* data = Field(fields, size, Tag("DATA"), length);
	if (name == nullptr || nameLength < 4 || data == nullptr || length < 24) {
		reference.world = 0;
		return reference;
	}
	reference.hasPlace = true;
	reference.base = Remap(U32(name), table);
	std::memcpy(reference.place, data, 24);
	if (const std::uint8_t* scale = Field(fields, size, Tag("XSCL"), length); scale != nullptr && length >= 4) {
		reference.scale = F32(scale);
		reference.hasScale = true;
	}
	if (const std::uint8_t* parent = Field(fields, size, Tag("XESP"), length); parent != nullptr && length >= 8) {
		reference.enableParent = Remap(U32(parent), table);
		reference.enableFlags = U32(parent + 4);
		reference.hasEnableParent = true;
	}
	return reference;
}

// A compressed record's fields: their size, then a zlib stream (TESFile::DecompressCurrentForm 0x00450550). `fields` and
// `size` are the unpacked ones afterwards, in `room`. A record without any fields has nothing to unpack.
inline bool Unpack(const std::uint8_t*& fields, std::uint32_t& size, std::vector<std::uint8_t>& room) {
	if (size == 0) {
		return true;
	}
	if (size < 4) {
		return false;
	}
	const std::uint32_t whole = U32(fields);
	if (whole / 1040 > size) {
		return false;  // no stream of this length unpacks to more than 1032 times itself: a broken size
	}
	if (room.size() < whole) {
		room.resize(whole);
	}
	std::size_t made = 0;
	if (!inflate::Zlib(fields + 4, size - 4, room.data(), whole, made)) {
		return false;
	}
	fields = room.data();
	size = static_cast<std::uint32_t>(made);
	return true;
}

inline void ReadRecord(const std::uint8_t* record, std::uint32_t world, const std::vector<std::uint8_t>& table, Sink& sink, WalkCounts& counts,
                       std::vector<std::uint8_t>& room) {
	const std::uint32_t tag = U32(record);
	const bool reference = tag == Tag("REFR");
	const bool base = tag == Tag("STAT") || tag == Tag("ACTI") || tag == Tag("TREE");
	if ((!reference && !base && tag != Tag("WRLD")) || reference != sink.ReadsReferences()) {
		return;
	}
	++counts.records;
	std::uint32_t size = U32(record + 4);
	const std::uint8_t* fields = record + kHeaderSize;
	if ((U32(record + 8) & kFlagCompressed) != 0) {
		if (!Unpack(fields, size, room)) {
			++counts.packedUnreadable;
			return;
		}
		++counts.packedRead;
	}
	if (reference) {
		sink.Ref(ReadReference(record, fields, size, world, table));
		return;
	}
	const std::uint32_t formId = Remap(U32(record + 12), table);
	if (base) {
		const BaseKind kind = tag == Tag("STAT") ? BaseKind::kStatic : tag == Tag("ACTI") ? BaseKind::kActivator : BaseKind::kTree;
		sink.Base(formId, kind, FieldText(fields, size, Tag("MODL")));
		return;
	}
	std::uint32_t length = 0;
	sink.World(formId, FieldText(fields, size, Tag("EDID")), Field(fields, size, Tag("WNAM"), length) != nullptr);
}

}  // namespace detail

// Walks one plugin's groups. Top groups other than the base objects', the worldspaces' and the interiors' are
// stepped over whole; inside, every STAT, ACTI, TREE, WRLD and REFR goes to the sink. A reference inside a
// worldspace's children carries that worldspace, any other carries 0. Not recursive: a stack of group ends.
inline WalkCounts Walk(const std::uint8_t* data, std::size_t size, const Header& header, const std::vector<std::uint8_t>& table, Sink& sink) {
	WalkCounts counts;
	struct Open {
		std::size_t end;
		std::uint32_t world;
	};
	std::vector<Open> open;
	std::vector<std::uint8_t> room;  // the unpacked fields of one compressed record after another
	std::size_t at = header.bodyStart;
	std::uint32_t world = 0;
	while (at + kHeaderSize <= size) {
		while (!open.empty() && at >= open.back().end) {
			open.pop_back();
		}
		world = open.empty() ? 0 : open.back().world;
		const std::uint8_t* item = data + at;
		const std::uint32_t itemSize = U32(item + 4);
		if (U32(item) == Tag("GRUP")) {
			if (itemSize < kHeaderSize || at + itemSize > size) {
				counts.truncated = true;
				break;
			}
			const std::uint32_t label = U32(item + 8);
			const std::uint32_t type = U32(item + 12);
			const bool wanted = type != 0 || label == Tag("STAT") || label == Tag("ACTI") || label == Tag("TREE") || label == Tag("WRLD") ||
			                    label == Tag("CELL");
			if (!wanted) {
				at += itemSize;
				continue;
			}
			open.push_back({at + itemSize, type == 1 ? Remap(label, table) : world});
			at += kHeaderSize;
			continue;
		}
		if (at + kHeaderSize + static_cast<std::size_t>(itemSize) > size) {
			counts.truncated = true;
			break;
		}
		detail::ReadRecord(item, world, table, sink, counts, room);
		at += kHeaderSize + itemSize;
	}
	return counts;
}

// --- names of the files that make a base object show in the distance ----------------------------------------------

inline void ReplaceAll(std::string& text, std::string_view from, std::string_view to) {
	for (std::size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) {
		text.replace(at, from.size(), to);
	}
}

// The path, in lower case and from Data, whose existence makes the base object a distant one.
inline std::string DistantFile(BaseKind kind, std::string_view model) {
	std::string name = Lower(model);
	ReplaceAll(name, kind == BaseKind::kTree ? ".spt" : ".nif", kind == BaseKind::kTree ? ".dds" : "_far.nif");
	const std::size_t first = name.find_first_not_of('\\');
	name.erase(0, first == std::string::npos ? name.size() : first);
	return (kind == BaseKind::kTree ? "textures\\trees\\billboards\\" : "meshes\\") + name;
}

// --- an archive's file names -----------------------------------------------------------------------------------

// How many bytes from an archive's start hold its folder and file names; 0 when the 36 header bytes are not an
// Oblivion archive's with both kinds of names.
inline std::uint64_t ArchiveNamesSize(const std::uint8_t* header, std::size_t size) {
	if (size < 36 || U32(header) != Tag("BSA\0") || (U32(header + 12) & 3) != 3) {
		return 0;
	}
	const std::uint64_t offset = U32(header + 8), folders = U32(header + 16), files = U32(header + 20);
	return offset + folders * 16 + U32(header + 24) + folders + files * 16 + U32(header + 28);
}

// Every file of an archive as "folder\\name" in lower case, from the first ArchiveNamesSize bytes. False when the
// tables do not fit the bytes.
template <typename Each>
bool ArchiveFiles(const std::uint8_t* data, std::size_t size, Each&& each) {
	if (ArchiveNamesSize(data, size) == 0 || ArchiveNamesSize(data, size) > size) {
		return false;
	}
	const std::uint32_t offset = U32(data + 8), folders = U32(data + 16), nameBytes = U32(data + 28);
	std::size_t at = static_cast<std::size_t>(offset) + static_cast<std::size_t>(folders) * 16;
	std::vector<std::pair<std::string, std::uint32_t>> list;
	for (std::uint32_t i = 0; i < folders; ++i) {
		const std::uint32_t count = U32(data + offset + i * 16 + 8);
		if (at + 1 > size) {
			return false;
		}
		const std::uint32_t length = data[at];
		if (length == 0 || at + 1 + length + static_cast<std::size_t>(count) * 16 > size) {
			return false;
		}
		list.emplace_back(Lower(std::string_view(reinterpret_cast<const char*>(data + at + 1), length - 1)), count);
		at += 1 + length + static_cast<std::size_t>(count) * 16;
	}
	const std::size_t end = at + nameBytes;
	if (end > size) {
		return false;
	}
	for (const auto& [folder, count] : list) {
		for (std::uint32_t i = 0; i < count; ++i) {
			const void* zero = at < end ? std::memchr(data + at, 0, end - at) : nullptr;
			if (zero == nullptr) {
				return false;
			}
			const std::size_t length = static_cast<const std::uint8_t*>(zero) - (data + at);
			each(folder + "\\" + Lower(std::string_view(reinterpret_cast<const char*>(data + at), length)));
			at += length + 1;
		}
	}
	return true;
}

// Whether a lower-case path from Data is one the lists ask about: a distant mesh or a tree's billboard.
inline bool AskedAbout(std::string_view path) {
	constexpr std::string_view kFar = "_far.nif", kBillboards = "textures\\trees\\billboards\\";
	return (path.size() > kFar.size() && path.substr(path.size() - kFar.size()) == kFar && path.substr(0, 7) == "meshes\\") ||
	       path.substr(0, kBillboards.size()) == kBillboards;
}

// --- a reference's row --------------------------------------------------------------------------------------------

// To the nearest whole number, a half to the even one (what the generators' language does).
inline double RoundHalfEven(double value) {
	const double floor = std::floor(value);
	const double rest = value - floor;
	if (rest > 0.5) {
		return floor + 1.0;
	}
	if (rest < 0.5) {
		return floor;
	}
	return std::fmod(floor, 2.0) == 0.0 ? floor : floor + 1.0;
}

// An angle brought into [0, turn): the remainder with the divisor's sign.
inline double WrapAngle(double angle) {
	constexpr double kTurn = 6.28318530718;
	double rest = std::fmod(angle, kTurn);
	if (rest != 0.0) {
		if (rest < 0.0) {
			rest += kTurn;
		}
	} else {
		rest = 0.0;
	}
	return rest;
}

struct Row {
	std::uint32_t base = 0;
	float position[3] = {};
	float angles[3] = {};
	float scale = 0.0f;
	float height = 0.0f;  // the reference's own z, before the rounding (not written)
	bool tree = false;    // its base object is a TREE (not written)
};

inline bool Hidden(const Reference& reference) {
	return (reference.flags & (kFlagDisabled | kFlagIgnored | kFlagDeleted)) != 0 ||
	       (reference.hasEnableParent && reference.enableFlags == 1 && reference.enableParent == kPlayerRef);
}

inline std::int32_t CellOf(float coordinate) {
	return static_cast<std::int32_t>(std::floor(static_cast<double>(coordinate) / 4096.0));
}

inline Row MakeRow(const Reference& reference) {
	Row row;
	row.base = reference.base;
	row.position[0] = static_cast<float>(RoundHalfEven(reference.place[0]) + 0.5);
	row.position[1] = static_cast<float>(RoundHalfEven(reference.place[1]) + 0.5);
	row.position[2] = static_cast<float>(RoundHalfEven(reference.place[2]) + 0.970703125);
	for (int i = 0; i < 3; ++i) {
		row.angles[i] = static_cast<float>(WrapAngle(reference.place[3 + i]));
	}
	double scale = reference.hasScale ? static_cast<double>(reference.scale) : 1.0;
	if (std::fabs(scale) < 0.01) {
		scale = 1.0;
	}
	row.scale = static_cast<float>(scale * 100.0 + 0.970001220703);
	row.height = reference.place[2];
	return row;
}

// --- the lists ----------------------------------------------------------------------------------------------------

struct CellKey {
	std::uint32_t world;
	std::int32_t x, y;
	bool operator<(const CellKey& other) const {
		return world != other.world ? world < other.world : x != other.x ? x < other.x : y < other.y;
	}
};

struct WorldInfo {
	std::string editorId;
	bool hasParent = false;
};

struct Lists {
	std::map<std::uint32_t, WorldInfo> worlds;
	std::map<CellKey, std::vector<std::pair<std::uint32_t, Row>>> cells;  // (reference's form id, its row)
	std::uint32_t placements = 0;
};

// Collects the base objects of every plugin (pass one, any order of files, the later file wins by its index), then
// the references, the plugins handed in from the LAST to the first: the first record met for a form id is the one
// that counts. Only an override of an earlier file's record has to be remembered - a file's own records cannot be
// met again in an earlier file.
class Builder : public Sink {
public:
	bool ReadsReferences() const override { return m_pass == 2; }
	// Pass one: call for every plugin, first to last.
	void Base(std::uint32_t formId, BaseKind kind, const std::string& model) override {
		if (m_pass == 1) {
			m_bases[formId] = {kind, model};
		}
	}
	void World(std::uint32_t formId, const std::string& editorId, bool hasParent) override {
		if (m_pass == 1) {
			m_lists.worlds[formId] = {editorId, hasParent};
		}
	}
	void Ref(const Reference& reference) override {
		if (m_pass != 2) {
			return;
		}
		const bool own = (reference.formId >> 24) == m_file;
		if (m_overridden.count(reference.formId) != 0) {
			return;
		}
		if (!own) {
			m_overridden.insert(reference.formId);
		}
		if (reference.world == 0 || !reference.hasPlace || m_distant.count(reference.base) == 0 || Hidden(reference)) {
			return;
		}
		const std::int32_t x = CellOf(reference.place[0]);
		const std::int32_t y = CellOf(reference.place[1]);
		if (std::abs(x) > 1000 || std::abs(y) > 1000) {
			return;
		}
		Row row = MakeRow(reference);
		row.tree = m_bases[reference.base].kind == BaseKind::kTree;
		m_lists.cells[{reference.world, x, y}].emplace_back(reference.formId, row);
		++m_lists.placements;
	}

	// Between the passes: which base objects show in the distance. `exists` answers for a lower-case path from Data.
	template <typename Exists>
	std::uint32_t ChooseDistant(Exists&& exists) {
		for (const auto& [formId, base] : m_bases) {
			if (!base.model.empty() && exists(DistantFile(base.kind, base.model))) {
				m_distant.insert(formId);
			}
		}
		m_pass = 2;
		return static_cast<std::uint32_t>(m_distant.size());
	}
	// Pass two: before each plugin's walk, its index in the load order.
	void BeginFile(std::uint32_t index) { m_file = index; }

	// After pass two: each cell's rows in the references' form id order.
	Lists& Finish() {
		for (auto& [key, rows] : m_lists.cells) {
			std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
		}
		return m_lists;
	}
	std::size_t BaseCount() const { return m_bases.size(); }
	// Every base object of one file of the load order: its form id and model.
	template <typename Each>
	void BasesOfFile(std::uint32_t index, Each&& each) const {
		for (const auto& [formId, base] : m_bases) {
			if ((formId >> 24) == index) {
				each(formId, base.model);
			}
		}
	}
	std::size_t OverrideCount() const { return m_overridden.size(); }

private:
	struct BaseObject {
		BaseKind kind;
		std::string model;
	};
	int m_pass = 1;
	std::uint32_t m_file = 0;
	std::unordered_map<std::uint32_t, BaseObject> m_bases;
	std::unordered_set<std::uint32_t> m_distant;
	std::unordered_set<std::uint32_t> m_overridden;
	Lists m_lists;
};

// --- the files' bytes ---------------------------------------------------------------------------------------------

inline void Put(std::vector<std::uint8_t>& out, const void* bytes, std::size_t size) {
	const auto* from = static_cast<const std::uint8_t*>(bytes);
	out.insert(out.end(), from, from + size);
}

// A cell's file: the count of base objects; a base object's form id, its count of rows, all positions, all angles,
// all scales. `rows` in the references' order.
inline std::vector<std::uint8_t> CellFile(const std::vector<std::pair<std::uint32_t, Row>>& rows) {
	std::map<std::uint32_t, std::vector<const Row*>> byBase;
	for (const auto& [formId, row] : rows) {
		byBase[row.base].push_back(&row);
	}
	std::vector<std::uint8_t> out;
	out.reserve(4 + byBase.size() * 8 + rows.size() * 28);
	const std::uint32_t bases = static_cast<std::uint32_t>(byBase.size());
	Put(out, &bases, 4);
	for (const auto& [base, list] : byBase) {
		const std::uint32_t count = static_cast<std::uint32_t>(list.size());
		Put(out, &base, 4);
		Put(out, &count, 4);
		for (const Row* row : list) {
			Put(out, row->position, 12);
		}
		for (const Row* row : list) {
			Put(out, row->angles, 12);
		}
		for (const Row* row : list) {
			Put(out, &row->scale, 4);
		}
	}
	return out;
}

// A worldspace's list of cells that have distant objects: y then x as 16-bit numbers a cell, then the flags
// (trees 1, objects 2, and 4 as the generators write it).
inline std::vector<std::uint8_t> WorldFile(const std::vector<std::pair<std::int32_t, std::int32_t>>& cells) {
	std::vector<std::uint8_t> out;
	for (const auto& [x, y] : cells) {
		const std::int16_t pair[2] = {static_cast<std::int16_t>(y), static_cast<std::int16_t>(x)};
		Put(out, pair, 4);
	}
	const std::uint32_t flags = 7;
	Put(out, &flags, 4);
	return out;
}

// --- a generator's merged cell meshes --------------------------------------------------------------------------

// slowLODGen puts a cell's distant buildings into one mesh: it writes Meshes\\MergedLOD\\<world>_<x>_<y>_far.nif, a
// STAT for it into MergedLOD.esm (its model MergedLOD\\<world>_<x>_<y>.nif), and into the cell's file ONE row of
// that STAT in place of the rows it merged - at the cell's middle, at the merged references' mean height. Such a
// file is worth keeping (one draw a cell and material instead of one an object) as long as it still says what the
// load order says; the mesh itself cannot be asked what went into it, so the file is checked against the lists.

// The cell a merged mesh's model names: "mergedlod\\<world>_<x>_<y>.nif", any case. False for any other model.
inline bool MergedCellOfModel(std::string_view model, std::string& world, std::int32_t& x, std::int32_t& y) {
	const std::string name = Lower(model);
	constexpr std::string_view kFolder = "mergedlod\\", kEnding = ".nif";
	const std::size_t start = name.find_first_not_of('\\');
	if (start == std::string::npos || name.compare(start, kFolder.size(), kFolder) != 0 || name.size() < start + kFolder.size() + kEnding.size() ||
	    name.compare(name.size() - kEnding.size(), kEnding.size(), kEnding) != 0) {
		return false;
	}
	const std::string stem = name.substr(start + kFolder.size(), name.size() - start - kFolder.size() - kEnding.size());
	const std::size_t second = stem.rfind('_');
	const std::size_t first = second == std::string::npos || second == 0 ? std::string::npos : stem.rfind('_', second - 1);
	if (first == std::string::npos || first == 0) {
		return false;
	}
	const auto number = [](const std::string& text, std::int32_t& value) {
		if (text.empty() || text.size() > 6) {
			return false;
		}
		std::size_t at = text[0] == '-' ? 1 : 0;
		if (at == text.size()) {
			return false;
		}
		value = 0;
		for (; at < text.size(); ++at) {
			if (text[at] < '0' || text[at] > '9') {
				return false;
			}
			value = value * 10 + (text[at] - '0');
		}
		value = text[0] == '-' ? -value : value;
		return true;
	};
	world = stem.substr(0, first);
	return number(stem.substr(first + 1, second - first - 1), x) && number(stem.substr(second + 1), y);
}

// A row as the file holds it: the base object and the 28 bytes.
struct FileRow {
	std::uint32_t base = 0;
	float position[3] = {};
	float angles[3] = {};
	float scale = 0.0f;
	bool operator<(const FileRow& other) const { return std::memcmp(this, &other, sizeof(FileRow)) < 0; }
};
static_assert(sizeof(FileRow) == 32, "no padding: rows are compared as bytes");

// A cell file's rows. False when its counts do not fit its size.
inline bool ReadCellFile(const std::uint8_t* data, std::size_t size, std::vector<FileRow>& rows) {
	rows.clear();
	if (size < 4) {
		return false;
	}
	const std::uint32_t bases = U32(data);
	std::size_t at = 4;
	for (std::uint32_t i = 0; i < bases; ++i) {
		if (at + 8 > size) {
			return false;
		}
		const std::uint32_t base = U32(data + at), count = U32(data + at + 4);
		at += 8;
		if (count > (size - at) / 28) {
			return false;
		}
		for (std::uint32_t k = 0; k < count; ++k) {
			FileRow row;
			row.base = base;
			std::memcpy(row.position, data + at + 12 * k, 12);
			std::memcpy(row.angles, data + at + 12 * count + 12 * k, 12);
			std::memcpy(&row.scale, data + at + 24 * count + 4 * k, 4);
			rows.push_back(row);
		}
		at += static_cast<std::size_t>(count) * 28;
	}
	return at == size;
}

enum class MergeFit : std::uint8_t {
	kFits,          // the file says what the lists say, with one merged row for everything it does not name
	kNoMergedRow,   // nothing merged in the file
	kRowsChanged,   // a row of the file is not in the lists any more (moved, removed, another base object)
	kTreeLeftOver,  // the lists hold a tree the file does not: trees are never merged, so it is new
	kTooFew,        // fewer than two references left for the merged mesh
	kPlaceChanged,  // the merged row does not stand where today's references put it (their mean height changed)
};

// Whether a generator's cell file still fits the lists' rows for the cell (`mine`, in the references' form id
// order). `mergedId` is the cell's merged mesh's base object today. Form ids are compared without their first byte, the
// plugin's place in the load order: the file has the places of the generator's run, and a master added in front since
// moves them all while the cell stays what it was. `kept` gets the rows to serve, with today's ids (the merged row last).
inline MergeFit FitsMergedFile(const std::vector<std::pair<std::uint32_t, Row>>& mine, const std::vector<FileRow>& file, std::int32_t x,
                               std::int32_t y, std::uint32_t mergedId, std::vector<std::pair<std::uint32_t, Row>>* kept = nullptr) {
	constexpr std::uint32_t kObject = 0x00FFFFFF;
	Row expected;
	expected.base = mergedId;
	expected.position[0] = static_cast<float>(RoundHalfEven((x + 0.5) * 4096.0) + 0.5);
	expected.position[1] = static_cast<float>(RoundHalfEven((y + 0.5) * 4096.0) + 0.5);
	expected.scale = static_cast<float>(100.0 + 0.970001220703);
	const FileRow* mergedRow = nullptr;
	std::map<FileRow, int> named;
	if (kept != nullptr) {
		kept->clear();
	}
	for (const FileRow& given : file) {
		FileRow row = given;
		if ((row.base & kObject) == (mergedId & kObject) && row.position[0] == expected.position[0] && row.position[1] == expected.position[1]) {
			if (mergedRow != nullptr) {
				return MergeFit::kRowsChanged;
			}
			mergedRow = &given;
		} else {
			row.base &= kObject;
			++named[row];
		}
	}
	if (mergedRow == nullptr) {
		return MergeFit::kNoMergedRow;
	}
	double heights = 0.0;
	std::uint32_t left = 0;
	for (const auto& [formId, row] : mine) {
		FileRow key;
		key.base = row.base & kObject;
		std::memcpy(key.position, row.position, 12);
		std::memcpy(key.angles, row.angles, 12);
		key.scale = row.scale;
		const auto found = named.find(key);
		if (found != named.end() && found->second > 0) {
			--found->second;
			if (kept != nullptr) {
				kept->emplace_back(formId, row);
			}
			continue;
		}
		if (row.tree) {
			return MergeFit::kTreeLeftOver;
		}
		heights += static_cast<double>(row.height);
		++left;
	}
	for (const auto& [row, count] : named) {
		if (count != 0) {
			return MergeFit::kRowsChanged;
		}
	}
	if (left < 2) {
		return MergeFit::kTooFew;
	}
	expected.position[2] = static_cast<float>(RoundHalfEven(heights / left) + 0.970703125);
	if (std::memcmp(expected.position, mergedRow->position, 12) != 0 || std::memcmp(expected.angles, mergedRow->angles, 12) != 0 ||
	    expected.scale != mergedRow->scale) {
		return MergeFit::kPlaceChanged;
	}
	if (kept != nullptr) {
		kept->emplace_back(0xFFFFFFFFu, expected);
	}
	return MergeFit::kFits;
}

// --- the load order and the fingerprint ---------------------------------------------------------------------------

// The active plugins' names from Plugins.txt: a name a line, '#' lines and empty ones left out.
inline std::vector<std::string> PluginNames(std::string_view text) {
	std::vector<std::string> names;
	std::size_t at = 0;
	while (at < text.size()) {
		std::size_t end = text.find('\n', at);
		if (end == std::string_view::npos) {
			end = text.size();
		}
		std::string_view line = text.substr(at, end - at);
		while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
			line.remove_suffix(1);
		}
		while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) {
			line.remove_prefix(1);
		}
		if (!line.empty() && line.front() != '#') {
			names.emplace_back(line);
		}
		at = end + 1;
	}
	return names;
}

struct PluginFile {
	std::string name;
	bool esm = false;
	std::uint64_t written = 0;  // the file's last write time
	std::uint64_t size = 0;
};

// The load order: master files first, then by the time last written; equal times keep the list's order.
inline void SortLoadOrder(std::vector<PluginFile>& files) {
	std::stable_sort(files.begin(), files.end(), [](const PluginFile& a, const PluginFile& b) {
		return a.esm != b.esm ? a.esm : a.written < b.written;
	});
}

// FNV-1a over what the lists depend on, fed piece by piece.
class Fingerprint {
public:
	void Add(const void* bytes, std::size_t size) {
		const auto* at = static_cast<const std::uint8_t*>(bytes);
		for (std::size_t i = 0; i < size; ++i) {
			m_hash = (m_hash ^ at[i]) * 0x100000001B3ull;
		}
	}
	void Add(std::string_view text) {
		Add(text.data(), text.size());
		const char end = 0;
		Add(&end, 1);
	}
	void Add(std::uint64_t value) { Add(&value, sizeof(value)); }
	std::uint64_t Value() const { return m_hash; }

private:
	std::uint64_t m_hash = 0xCBF29CE484222325ull;
};

}  // namespace obng::plugin::lod_lists
