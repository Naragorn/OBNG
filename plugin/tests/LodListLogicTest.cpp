// [Route] LodLists (plugin/src/LodListLogic.h): a plugin's header and masters, the walk over its groups (which
// groups are entered, which worldspace a reference carries), the override rules (a later file wins, an empty
// record still replaces, a move into an interior removes), the hidden references, the row's numbers, the cell of a
// position, the files' bytes, the archive's names, the load order and the plugin list.

#include "LodListLogic.h"
#include "InflateLogic.h"
#include "Check.h"

// A check that names itself by its expression.
#define CHECK(condition) Check((condition), #condition)

#include <cstring>
#include <string>
#include <vector>

namespace ll = obng::plugin::lod_lists;

namespace {

using Bytes = std::vector<std::uint8_t>;

void Put32(Bytes& out, std::uint32_t value) { ll::Put(out, &value, 4); }
void PutTag(Bytes& out, const char* tag) { ll::Put(out, tag, 4); }

Bytes Field(const char* tag, const Bytes& body) {
	Bytes out;
	PutTag(out, tag);
	const std::uint16_t size = static_cast<std::uint16_t>(body.size());
	ll::Put(out, &size, 2);
	ll::Put(out, body.data(), body.size());
	return out;
}

Bytes Text(const char* text) { return Bytes(text, text + std::strlen(text) + 1); }

Bytes Join(std::initializer_list<Bytes> parts) {
	Bytes out;
	for (const Bytes& part : parts) {
		out.insert(out.end(), part.begin(), part.end());
	}
	return out;
}

Bytes Record(const char* tag, std::uint32_t flags, std::uint32_t formId, const Bytes& fields) {
	Bytes out;
	PutTag(out, tag);
	Put32(out, static_cast<std::uint32_t>(fields.size()));
	Put32(out, flags);
	Put32(out, formId);
	Put32(out, 0);
	out.insert(out.end(), fields.begin(), fields.end());
	return out;
}

Bytes Group(std::uint32_t label, std::uint32_t type, const Bytes& body) {
	Bytes out;
	PutTag(out, "GRUP");
	Put32(out, static_cast<std::uint32_t>(body.size() + 20));
	Put32(out, label);
	Put32(out, type);
	Put32(out, 0);
	out.insert(out.end(), body.begin(), body.end());
	return out;
}

Bytes Floats(std::initializer_list<float> values) {
	Bytes out;
	for (float value : values) {
		ll::Put(out, &value, 4);
	}
	return out;
}

Bytes Ids(std::initializer_list<std::uint32_t> values) {
	Bytes out;
	for (std::uint32_t value : values) {
		Put32(out, value);
	}
	return out;
}

Bytes Ref(std::uint32_t formId, std::uint32_t base, float x, float y, float z, std::uint32_t flags = 0, const Bytes& more = {}) {
	return Record("REFR", flags, formId, Join({Field("NAME", Ids({base})), Field("DATA", Floats({x, y, z, 0.0f, 0.0f, 0.0f})), more}));
}

Bytes Plugin(bool esm, std::initializer_list<const char*> masters, const Bytes& body) {
	Bytes fields = Field("HEDR", Bytes(12));
	for (const char* master : masters) {
		const Bytes one = Join({Field("MAST", Text(master)), Field("DATA", Bytes(8))});
		fields.insert(fields.end(), one.begin(), one.end());
	}
	return Join({Record("TES4", esm ? 1u : 0u, 0, fields), body});
}

// A master with a worldspace 0x3C "Tamriel", a static 0x100 with a far mesh, a tree 0x101, a static 0x102 without,
// and references in the worldspace's children.
Bytes Master() {
	const Bytes statics = Group(ll::Tag("STAT"), 0, Join({Record("STAT", 0, 0x100, Join({Field("EDID", Text("House")), Field("MODL", Text("Arch\\House01.NIF"))})),
	                                                     Record("STAT", 0, 0x102, Field("MODL", Text("Rock.nif")))}));
	const Bytes trees = Group(ll::Tag("TREE"), 0, Record("TREE", 0, 0x101, Field("MODL", Text("Oak.spt"))));
	const Bytes skipped = Group(ll::Tag("WEAP"), 0, Ref(0x999, 0x100, 0, 0, 0));  // a top group never entered
	const Bytes children = Group(0x3C, 1, Group(0x500, 6, Group(0x500, 9, Join({
	    Ref(0x200, 0x100, 5000.4f, -10.0f, 7.5f),
	    Ref(0x201, 0x101, 100.5f, 4096.0f, 2.5f),
	    Ref(0x202, 0x102, 1.0f, 1.0f, 1.0f),
	    Ref(0x203, 0x100, 20.0f, 20.0f, 0.0f, ll::kFlagDisabled),
	    Ref(0x204, 0x100, 30.0f, 30.0f, 0.0f, 0, Field("XESP", Ids({0x14, 1}))),
	    Ref(0x205, 0x100, 40.0f, 40.0f, 0.0f, 0, Field("XESP", Ids({0x14, 0}))),
	    Ref(0x206, 0x100, 50.0f, 50.0f, 0.0f),
	    Ref(0x207, 0x100, 60.0f, 60.0f, 0.0f),
	    Ref(0x208, 0x100, 70.0f, 70.0f, 0.0f, 0, Field("XSCL", Floats({0.0f}))),
	    Ref(0x209, 0x100, 5000000.0f, 0.0f, 0.0f),
	}))));
	const Bytes worlds = Group(ll::Tag("WRLD"), 0, Join({Record("WRLD", 0, 0x3C, Field("EDID", Text("Tamriel"))), children,
	                                                     Record("WRLD", 0, 0x3D, Join({Field("EDID", Text("Town")), Field("WNAM", Ids({0x3C}))}))}));
	return Plugin(true, {}, Join({skipped, statics, trees, worlds}));
}

// A plugin on the master: deletes 0x206 with an empty record, moves 0x207 into an interior, adds its own reference.
Bytes Patch() {
	const Bytes interiors = Group(ll::Tag("CELL"), 0, Group(0, 2, Group(0, 3, Group(0x700, 6, Group(0x700, 9, Ref(0x207, 0x100, 60.0f, 60.0f, 0.0f))))));
	const Bytes children = Group(0x3C, 1, Group(0x500, 6, Group(0x500, 9, Join({Record("REFR", ll::kFlagDeleted, 0x206, {}),
	                                                                           Ref(0x01000800, 0x100, -1.0f, -4097.0f, 3.0f)}))));
	return Plugin(false, {"Master.esm"}, Join({interiors, Group(ll::Tag("WRLD"), 0, children)}));
}

ll::Lists BuildLists(const std::vector<Bytes>& plugins, const std::vector<std::string>& order, ll::Builder& builder) {
	std::vector<ll::Header> headers;
	std::vector<std::vector<std::uint8_t>> tables(plugins.size());
	for (std::size_t i = 0; i < plugins.size(); ++i) {
		headers.push_back(ll::ReadHeader(plugins[i].data(), plugins[i].size()));
		CHECK(headers[i].valid);
		CHECK(ll::IndexTable(headers[i], order, i, tables[i]));
		const ll::WalkCounts counts = ll::Walk(plugins[i].data(), plugins[i].size(), headers[i], tables[i], builder);
		CHECK(!counts.truncated);
	}
	builder.ChooseDistant([](const std::string& path) { return path == "meshes\\arch\\house01_far.nif" || path == "textures\\trees\\billboards\\oak.dds"; });
	for (std::size_t i = plugins.size(); i-- > 0;) {
		builder.BeginFile(static_cast<std::uint32_t>(i));
		ll::Walk(plugins[i].data(), plugins[i].size(), headers[i], tables[i], builder);
	}
	return builder.Finish();
}

void TestHeaderAndTable() {
	Section("A plugin's header, its masters and the form id table");
	const Bytes patch = Patch();
	const ll::Header header = ll::ReadHeader(patch.data(), patch.size());
	CHECK(header.valid && !header.esm && header.masters.size() == 1 && header.masters[0] == "Master.esm");
	std::vector<std::uint8_t> table;
	CHECK(ll::IndexTable(header, {"other.esm", "master.esm", "patch.esp"}, 2, table));
	CHECK(table.size() == 2 && table[0] == 1 && table[1] == 2);
	CHECK(ll::Remap(0x00000206, table) == 0x01000206);
	CHECK(ll::Remap(0x01000800, table) == 0x02000800);
	CHECK(ll::Remap(0x07000800, table) == 0x02000800);  // an index past the masters is the file's own
	CHECK(!ll::IndexTable(header, {"patch.esp"}, 0, table));  // the master is not active
	const Bytes junk(30, 0x41);
	CHECK(!ll::ReadHeader(junk.data(), junk.size()).valid);
	CHECK(ll::ReadHeader(Master().data(), Master().size()).esm);
}

void TestMasterAlone() {
	Section("One master: which references become rows");
	ll::Builder builder;
	const ll::Lists lists = BuildLists({Master()}, {"master.esm"}, builder);
	CHECK(builder.BaseCount() == 3);
	CHECK(lists.worlds.at(0x3C).editorId == "Tamriel" && !lists.worlds.at(0x3C).hasParent);
	CHECK(lists.worlds.at(0x3D).hasParent);
	// 0x200, 0x205, 0x206, 0x207, 0x208 in cell (0,0)/(1,-1); the tree 0x201 in (0,1); not 0x202 (no far mesh),
	// 0x203 (disabled), 0x204 (opposite to the player), 0x209 (out of bounds), 0x999 (a group never entered).
	CHECK(lists.placements == 6);
	CHECK(lists.cells.size() == 3);
	const auto& far = lists.cells.at({0x3C, 1, -1});
	CHECK(far.size() == 1 && far[0].first == 0x200 && far[0].second.base == 0x100);
	CHECK(far[0].second.position[0] == 5000.5f && far[0].second.position[1] == -9.5f && far[0].second.position[2] == 8.970703125f);
	CHECK(lists.cells.at({0x3C, 0, 1}).size() == 1);
	const auto& home = lists.cells.at({0x3C, 0, 0});
	CHECK(home.size() == 4 && home[0].first == 0x205 && home[3].first == 0x208);
	CHECK(home[3].second.scale == static_cast<float>(100.970001220703));  // a scale of 0 counts as 1
}

void TestOverrides() {
	Section("A later plugin deletes, moves and adds");
	ll::Builder builder;
	const ll::Lists lists = BuildLists({Master(), Patch()}, {"master.esm", "patch.esp"}, builder);
	const auto& home = lists.cells.at({0x3C, 0, 0});
	// 0x206 deleted by an empty record, 0x207 moved into an interior: both gone.
	CHECK(home.size() == 2 && home[0].first == 0x205 && home[1].first == 0x208);
	const auto& added = lists.cells.at({0x3C, -1, -2});
	CHECK(added.size() == 1 && added[0].first == 0x01000800);
	CHECK(lists.placements == 5);
	CHECK(builder.OverrideCount() == 2);
}

void TestNumbers() {
	Section("A row's numbers and a position's cell");
	CHECK(ll::RoundHalfEven(2.5) == 2.0 && ll::RoundHalfEven(3.5) == 4.0 && ll::RoundHalfEven(-2.5) == -2.0 && ll::RoundHalfEven(-3.5) == -4.0);
	CHECK(ll::RoundHalfEven(2.4) == 2.0 && ll::RoundHalfEven(2.6) == 3.0 && ll::RoundHalfEven(-0.4) == 0.0);
	CHECK(ll::WrapAngle(0.0) == 0.0 && ll::WrapAngle(-0.0) == 0.0 && !std::signbit(ll::WrapAngle(-0.0)));
	CHECK(ll::WrapAngle(7.0) > 0.716 && ll::WrapAngle(7.0) < 0.717);
	CHECK(ll::WrapAngle(-1.0) > 5.283 && ll::WrapAngle(-1.0) < 5.284);
	CHECK(ll::CellOf(0.0f) == 0 && ll::CellOf(4095.9f) == 0 && ll::CellOf(4096.0f) == 1 && ll::CellOf(-0.1f) == -1 && ll::CellOf(-4096.0f) == -1 &&
	      ll::CellOf(-4096.1f) == -2);
	ll::Reference reference;
	reference.place[3] = -1.0f;
	reference.scale = 1.5f;
	reference.hasScale = true;
	const ll::Row row = ll::MakeRow(reference);
	CHECK(row.scale == static_cast<float>(150.970001220703));
	CHECK(row.angles[0] == static_cast<float>(ll::WrapAngle(-1.0)));
	CHECK(row.position[2] == 0.970703125f);
	reference.flags = ll::kFlagIgnored;
	CHECK(ll::Hidden(reference));
	reference.flags = ll::kFlagDeleted;
	CHECK(ll::Hidden(reference));
	reference.flags = 0x8000;
	CHECK(!ll::Hidden(reference));
}

void TestNames() {
	Section("The files that make a base object a distant one");
	CHECK(ll::DistantFile(ll::BaseKind::kStatic, "\\Arch\\House01.NIF") == "meshes\\arch\\house01_far.nif");
	CHECK(ll::DistantFile(ll::BaseKind::kActivator, "Door.nif") == "meshes\\door_far.nif");
	CHECK(ll::DistantFile(ll::BaseKind::kTree, "Oak.SPT") == "textures\\trees\\billboards\\oak.dds");
	CHECK(ll::DistantFile(ll::BaseKind::kStatic, "NoEnding") == "meshes\\noending");
	CHECK(ll::AskedAbout("meshes\\arch\\house01_far.nif") && ll::AskedAbout("textures\\trees\\billboards\\oak.dds"));
	CHECK(!ll::AskedAbout("meshes\\arch\\house01.nif") && !ll::AskedAbout("textures\\x_far.nif") && !ll::AskedAbout("_far.nif"));
}

void TestFiles() {
	Section("The cell file's and the worldspace file's bytes");
	std::vector<std::pair<std::uint32_t, ll::Row>> rows(3);
	rows[0] = {1, {0x200, {1.5f, 2.5f, 3.5f}, {0.1f, 0.2f, 0.3f}, 100.97f}};
	rows[1] = {2, {0x100, {4.5f, 5.5f, 6.5f}, {0.0f, 0.0f, 0.0f}, 200.97f}};
	rows[2] = {3, {0x200, {7.5f, 8.5f, 9.5f}, {0.4f, 0.5f, 0.6f}, 300.97f}};
	const Bytes file = ll::CellFile(rows);
	CHECK(file.size() == 4 + 2 * 8 + 3 * 28);
	CHECK(ll::U32(file.data()) == 2 && ll::U32(file.data() + 4) == 0x100 && ll::U32(file.data() + 8) == 1);
	const std::uint8_t* second = file.data() + 4 + 8 + 28;
	CHECK(ll::U32(second) == 0x200 && ll::U32(second + 4) == 2);
	CHECK(ll::F32(second + 8) == 1.5f && ll::F32(second + 8 + 12) == 7.5f);      // positions together
	CHECK(ll::F32(second + 8 + 24) == 0.1f && ll::F32(second + 8 + 36) == 0.4f);  // then angles
	CHECK(ll::F32(second + 8 + 48) == 100.97f && ll::F32(second + 8 + 52) == 300.97f);
	const Bytes world = ll::WorldFile({{-3, 7}, {2, -1}});
	const std::uint8_t expected[] = {7, 0, 0xFD, 0xFF, 0xFF, 0xFF, 2, 0, 7, 0, 0, 0};
	CHECK(world.size() == sizeof(expected) && std::memcmp(world.data(), expected, sizeof(expected)) == 0);
}

void TestArchive() {
	Section("An archive's file names");
	// Two folders (one file, two files), names block after the folder blocks.
	Bytes bsa;
	PutTag(bsa, "BSA");
	bsa[3] = 0;
	const Bytes names = Join({Text("A_far.NIF"), Text("b.dds"), Text("c.nif")});
	const char* folders[2] = {"meshes\\x", "Textures\\Trees\\Billboards"};
	std::uint32_t folderNames = 0;
	for (const char* folder : folders) {
		folderNames += static_cast<std::uint32_t>(std::strlen(folder) + 1);
	}
	for (std::uint32_t value : {0x67u, 36u, 3u, 2u, 3u, folderNames, static_cast<std::uint32_t>(names.size()), 0u}) {
		Put32(bsa, value);
	}
	const std::uint32_t counts[2] = {1, 2};
	for (std::uint32_t count : counts) {
		ll::Put(bsa, Bytes(8).data(), 8);
		Put32(bsa, count);
		Put32(bsa, 0);
	}
	for (int i = 0; i < 2; ++i) {
		bsa.push_back(static_cast<std::uint8_t>(std::strlen(folders[i]) + 1));
		const Bytes name = Text(folders[i]);
		bsa.insert(bsa.end(), name.begin(), name.end());
		bsa.resize(bsa.size() + counts[i] * 16);
	}
	bsa.insert(bsa.end(), names.begin(), names.end());
	CHECK(ll::ArchiveNamesSize(bsa.data(), bsa.size()) == bsa.size());
	std::vector<std::string> files;
	CHECK(ll::ArchiveFiles(bsa.data(), bsa.size(), [&](std::string path) { files.push_back(std::move(path)); }));
	CHECK(files.size() == 3 && files[0] == "meshes\\x\\a_far.nif" && files[1] == "textures\\trees\\billboards\\b.dds" &&
	      files[2] == "textures\\trees\\billboards\\c.nif");
	CHECK(!ll::ArchiveFiles(bsa.data(), bsa.size() - 3, [](std::string) {}));  // cut short
	bsa[12] = 1;                                                              // no file names
	CHECK(ll::ArchiveNamesSize(bsa.data(), bsa.size()) == 0);
}

void TestLoadOrder() {
	Section("The plugin list, the load order and the fingerprint");
	const std::vector<std::string> names = ll::PluginNames("# a comment\r\nOblivion.esm\r\n\r\n  Mod B.esp \r\nMod A.esp");
	CHECK(names.size() == 3 && names[0] == "Oblivion.esm" && names[1] == "Mod B.esp" && names[2] == "Mod A.esp");
	std::vector<ll::PluginFile> files = {{"late.esp", false, 30, 1}, {"early.esp", false, 10, 1}, {"b.esm", true, 50, 1}, {"a.esm", true, 40, 1},
	                                     {"tie1.esp", false, 20, 1}, {"tie2.esp", false, 20, 1}};
	ll::SortLoadOrder(files);
	const char* expected[] = {"a.esm", "b.esm", "early.esp", "tie1.esp", "tie2.esp", "late.esp"};
	for (int i = 0; i < 6; ++i) {
		CHECK(files[i].name == expected[i]);
	}
	ll::Fingerprint one, two, three;
	one.Add(std::string_view("ab"));
	one.Add(std::string_view("c"));
	two.Add(std::string_view("a"));
	two.Add(std::string_view("bc"));
	three.Add(std::string_view("ab"));
	three.Add(std::string_view("c"));
	CHECK(one.Value() != two.Value() && one.Value() == three.Value());
}

void TestMergedFiles() {
	Section("A generator's merged cell file: the model's cell, the file's rows, whether it still fits");
	std::string world;
	std::int32_t x = 0, y = 0;
	CHECK(ll::MergedCellOfModel("MergedLOD\\Tamriel_-12_7.NIF", world, x, y) && world == "tamriel" && x == -12 && y == 7);
	CHECK(ll::MergedCellOfModel("\\mergedlod\\se_world_3_-4.nif", world, x, y) && world == "se_world" && x == 3 && y == -4);
	CHECK(!ll::MergedCellOfModel("Arch\\House01.nif", world, x, y));
	CHECK(!ll::MergedCellOfModel("MergedLOD\\Tamriel_x_7.nif", world, x, y) && !ll::MergedCellOfModel("MergedLOD\\_1_2.nif", world, x, y));
	CHECK(!ll::MergedCellOfModel("MergedLOD\\Tamriel_1_-.nif", world, x, y));

	// The lists' cell (2, -1): a tree and three houses at heights 10, 20, 31.
	const auto make = [](std::uint32_t formId, std::uint32_t base, float px, float z, bool tree) {
		ll::Reference reference;
		reference.base = base;
		reference.place[0] = px;
		reference.place[1] = -100.0f;
		reference.place[2] = z;
		ll::Row row = ll::MakeRow(reference);
		row.tree = tree;
		return std::pair<std::uint32_t, ll::Row>(formId, row);
	};
	std::vector<std::pair<std::uint32_t, ll::Row>> mine = {make(1, 0x101, 9000.0f, 5.0f, true), make(2, 0x100, 9100.0f, 10.0f, false),
	                                                       make(3, 0x100, 9200.0f, 20.0f, false), make(4, 0x100, 9300.0f, 31.0f, false)};
	// The generator's file: the tree, and one merged row at the cell's middle and the mean height (61 / 3 -> 20).
	ll::Row merged;
	merged.base = 0x02000800;
	merged.position[0] = 2.5f * 4096.0f + 0.5f;
	merged.position[1] = -0.5f * 4096.0f + 0.5f;
	merged.position[2] = 20.970703125f;
	merged.scale = static_cast<float>(100.970001220703);
	const auto fileOf = [&](std::vector<std::pair<std::uint32_t, ll::Row>> rows) {
		std::vector<ll::FileRow> parsed;
		const Bytes bytes = ll::CellFile(rows);
		CHECK(ll::ReadCellFile(bytes.data(), bytes.size(), parsed));
		return parsed;
	};
	constexpr std::uint32_t kMergedId = 0x02000800;
	const std::vector<ll::FileRow> file = fileOf({mine[0], {9, merged}});
	CHECK(file.size() == 2);
	CHECK(ll::FitsMergedFile(mine, file, 2, -1, kMergedId) == ll::MergeFit::kFits);
	// A house added since (the mean height moves): the merged mesh would stand elsewhere.
	auto more = mine;
	more.push_back(make(5, 0x100, 9400.0f, 200.0f, false));
	CHECK(ll::FitsMergedFile(more, file, 2, -1, kMergedId) == ll::MergeFit::kPlaceChanged);
	// A tree added since.
	auto treed = mine;
	treed.push_back(make(6, 0x101, 9500.0f, 5.0f, true));
	CHECK(ll::FitsMergedFile(treed, file, 2, -1, kMergedId) == ll::MergeFit::kTreeLeftOver);
	// The file's tree is gone from the lists.
	const std::vector<std::pair<std::uint32_t, ll::Row>> noTree(mine.begin() + 1, mine.end());
	CHECK(ll::FitsMergedFile(noTree, file, 2, -1, kMergedId) == ll::MergeFit::kRowsChanged);
	// Only one house left for the merged mesh.
	const std::vector<std::pair<std::uint32_t, ll::Row>> one = {mine[0], mine[1]};
	CHECK(ll::FitsMergedFile(one, file, 2, -1, kMergedId) != ll::MergeFit::kFits);
	// A file without a merged row, and one with two.
	CHECK(ll::FitsMergedFile(mine, fileOf(mine), 2, -1, kMergedId) == ll::MergeFit::kNoMergedRow);
	CHECK(ll::FitsMergedFile(mine, fileOf({mine[0], {9, merged}, {10, merged}}), 2, -1, kMergedId) == ll::MergeFit::kRowsChanged);
	// The same file asked for another cell: its merged row does not stand at that cell's middle.
	CHECK(ll::FitsMergedFile(mine, file, 3, -1, kMergedId) != ll::MergeFit::kFits);
	// What is served for a cell that fits: the generator's own bytes.
	std::vector<std::pair<std::uint32_t, ll::Row>> kept;
	CHECK(ll::FitsMergedFile(mine, file, 2, -1, kMergedId, &kept) == ll::MergeFit::kFits);
	CHECK(ll::CellFile(kept) == ll::CellFile({mine[0], {9, merged}}));
	// A master added in front since the generator ran: every form id's first byte moves, the file has the old ones.
	// It still fits, and what is served carries today's ids.
	auto moved = mine;
	for (auto& [formId, row] : moved) {
		row.base += 0x01000000;
	}
	ll::Row movedMerged = merged;
	movedMerged.base = 0x03000800;
	CHECK(ll::FitsMergedFile(moved, file, 2, -1, 0x03000800, &kept) == ll::MergeFit::kFits);
	CHECK(ll::CellFile(kept) == ll::CellFile({moved[0], {9, movedMerged}}));
	// The mesh a merged cell needs: without it on disk or in an archive the buildings would be gone.
	CHECK(ll::DistantFile(ll::BaseKind::kStatic, "MergedLOD\\Tamriel_-12_7.nif") == "meshes\\mergedlod\\tamriel_-12_7_far.nif");
	// A cut-off file.
	const Bytes bytes = ll::CellFile(mine);
	std::vector<ll::FileRow> parsed;
	CHECK(!ll::ReadCellFile(bytes.data(), bytes.size() - 1, parsed) && !ll::ReadCellFile(bytes.data(), 3, parsed));
}

void TestTruncatedAndCompressed() {
	Section("A cut-off plugin and a compressed record");
	Bytes master = Master();
	const ll::Header header = ll::ReadHeader(master.data(), master.size());
	std::vector<std::uint8_t> table;
	CHECK(ll::IndexTable(header, {"master.esm"}, 0, table));
	ll::Builder builder;
	CHECK(ll::Walk(master.data(), master.size() - 5, header, table, builder).truncated);  // the last group runs past the end
	const Bytes packed = Plugin(true, {}, Group(ll::Tag("STAT"), 0, Record("STAT", ll::kFlagCompressed, 0x100, Bytes(10))));
	const ll::Header packedHeader = ll::ReadHeader(packed.data(), packed.size());
	ll::Builder other;
	const ll::WalkCounts counts = ll::Walk(packed.data(), packed.size(), packedHeader, table, other);
	CHECK(counts.packedUnreadable == 1 && counts.packedRead == 0 && other.BaseCount() == 0);  // no zlib stream: counted, not read
}

// The record's fields as the Construction Set packs them: the size, then a zlib stream (here one stored block).
Bytes Packed(const Bytes& fields) {
	Bytes out = Ids({static_cast<std::uint32_t>(fields.size())});
	const std::uint16_t size = static_cast<std::uint16_t>(fields.size()), inverse = static_cast<std::uint16_t>(~size);
	const std::uint8_t head[] = {0x78, 0x01, 0x01};
	ll::Put(out, head, 3);
	ll::Put(out, &size, 2);
	ll::Put(out, &inverse, 2);
	out.insert(out.end(), fields.begin(), fields.end());
	const std::uint32_t check = obng::plugin::inflate::Adler32(fields.data(), fields.size());
	for (int shift = 24; shift >= 0; shift -= 8) {
		out.push_back(static_cast<std::uint8_t>(check >> shift));
	}
	return out;
}

// A plugin with every record but its header's packed; an empty record stays empty and only gets the flag.
Bytes PackAll(const Bytes& data, std::size_t at, std::size_t end) {
	Bytes out;
	while (at < end) {
		const std::uint32_t size = ll::U32(&data[at + 4]);
		if (ll::U32(&data[at]) == ll::Tag("GRUP")) {
			const Bytes body = PackAll(data, at + 20, at + size);
			const Bytes group = Group(ll::U32(&data[at + 8]), ll::U32(&data[at + 12]), body);
			out.insert(out.end(), group.begin(), group.end());
			at += size;
			continue;
		}
		const char tag[5] = {static_cast<char>(data[at]), static_cast<char>(data[at + 1]), static_cast<char>(data[at + 2]), static_cast<char>(data[at + 3]), 0};
		const auto first = data.begin() + static_cast<std::ptrdiff_t>(at + 20);
		const Bytes fields(first, first + static_cast<std::ptrdiff_t>(size));
		const Bytes record = Record(tag, ll::U32(&data[at + 8]) | ll::kFlagCompressed, ll::U32(&data[at + 12]), fields.empty() ? fields : Packed(fields));
		out.insert(out.end(), record.begin(), record.end());
		at += 20 + size;
	}
	return out;
}

Bytes PackPlugin(const Bytes& plain) {
	const std::size_t body = 20 + ll::U32(&plain[4]);
	return Join({Bytes(plain.begin(), plain.begin() + static_cast<std::ptrdiff_t>(body)), PackAll(plain, body, plain.size())});
}

void TestPackedPlugins() {
	Section("Packed plugins give the same lists");
	const std::vector<std::string> order = {"master.esm", "patch.esp"};
	ll::Builder plainBuilder, packedBuilder, mixedBuilder;
	const ll::Lists plain = BuildLists({Master(), Patch()}, order, plainBuilder);
	const ll::Lists packed = BuildLists({PackPlugin(Master()), PackPlugin(Patch())}, order, packedBuilder);
	const ll::Lists mixed = BuildLists({Master(), PackPlugin(Patch())}, order, mixedBuilder);  // the empty deleting record counts too
	CHECK(plain.placements > 0 && plain.placements == packed.placements && plain.placements == mixed.placements);
	CHECK(plain.cells.size() == packed.cells.size() && plain.cells.size() == mixed.cells.size());
	bool same = true;
	for (const auto& [key, rows] : plain.cells) {
		for (const ll::Lists* other : {&packed, &mixed}) {
			const auto found = other->cells.find(key);
			same = same && found != other->cells.end() && ll::CellFile(found->second) == ll::CellFile(rows);
		}
	}
	CHECK(same);
	CHECK(packed.worlds.at(0x3C).editorId == "Tamriel" && packed.worlds.at(0x3D).hasParent);
}

void TestPackedCounts() {
	Section("Each packed record is counted in the pass that reads it");
	const Bytes master = PackPlugin(Master());
	const ll::Header header = ll::ReadHeader(master.data(), master.size());
	std::vector<std::uint8_t> table;
	CHECK(ll::IndexTable(header, {"master.esm"}, 0, table));
	ll::Builder builder;
	const ll::WalkCounts first = ll::Walk(master.data(), master.size(), header, table, builder);
	CHECK(first.packedRead == 5 && first.packedUnreadable == 0);  // three base objects, two worldspaces
	builder.ChooseDistant([](const std::string&) { return true; });
	builder.BeginFile(0);
	const ll::WalkCounts second = ll::Walk(master.data(), master.size(), header, table, builder);
	CHECK(second.packedRead == 10 && second.packedUnreadable == 0);  // the ten references
	// A size no stream of that length can have is refused before any memory is asked for.
	Bytes huge = Ids({0xFFFFFFFFu, 0x00039C78u});
	const Bytes bad = Plugin(true, {}, Group(ll::Tag("STAT"), 0, Record("STAT", ll::kFlagCompressed, 0x100, huge)));
	const ll::Header badHeader = ll::ReadHeader(bad.data(), bad.size());
	ll::Builder other;
	CHECK(ll::Walk(bad.data(), bad.size(), badHeader, table, other).packedUnreadable == 1);
}

}  // namespace

int main() {
	TestHeaderAndTable();
	TestMasterAlone();
	TestOverrides();
	TestNumbers();
	TestNames();
	TestFiles();
	TestArchive();
	TestLoadOrder();
	TestMergedFiles();
	TestTruncatedAndCompressed();
	TestPackedPlugins();
	TestPackedCounts();
	return Failures();
}
