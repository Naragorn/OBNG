// [Probe] EditorIdKeys (plugin/src/EditorIdKeysLogic.h): each key of the editor-ID map against its form's editor ID
// now - the same storage, a copy, a stale key, an unreadable key, a form gone - over a fake map, with chains, empty
// buckets, a broken chain; and when the probe runs (the main menu, the first cell, every N seconds).

#include "Check.h"
#include "EditorIdKeysLogic.h"

#include <cstdint>
#include <map>
#include <string>

namespace ek = obng::plugin::editor_id_keys;

namespace {

// The map and the forms as the probe's port shows them.
struct Port {
	std::map<std::uint32_t, std::uint32_t> words;
	std::map<std::uint32_t, std::string> texts;      // readable strings by address
	std::map<std::uint32_t, std::uint32_t> formIds;   // form -> its id, for readable forms
	std::map<std::uint32_t, std::uint32_t> byId;      // the game's form table: id -> form
	std::map<std::uint32_t, std::uint32_t> editorIds; // form -> the address of its editor ID now

	std::uint32_t Read(std::uint32_t a) const {
		const auto f = words.find(a);
		return f != words.end() ? f->second : 0;
	}
	bool FormId(std::uint32_t form, std::uint32_t* id) const {
		const auto f = formIds.find(form);
		if (f == formIds.end()) {
			return false;
		}
		*id = f->second;
		return true;
	}
	std::uint32_t FormById(std::uint32_t id) const {
		const auto f = byId.find(id);
		return f != byId.end() ? f->second : 0;
	}
	std::uint32_t EditorId(std::uint32_t form) const {
		const auto f = editorIds.find(form);
		return f != editorIds.end() ? f->second : 0;
	}
	int Text(std::uint32_t key, std::uint32_t now) const {
		const auto k = texts.find(key);
		const auto n = texts.find(now);
		if (k == texts.end()) {
			return -1;
		}
		return n != texts.end() && k->second == n->second ? 1 : 0;
	}

	void Form(std::uint32_t form, std::uint32_t id, std::uint32_t editorId, const char* text) {
		formIds[form] = id;
		byId[id] = form;
		editorIds[form] = editorId;
		texts[editorId] = text;
	}
	void Item(std::uint32_t item, std::uint32_t next, std::uint32_t key, std::uint32_t form) {
		words[item + ek::kItemNext] = next;
		words[item + ek::kItemKey] = key;
		words[item + ek::kItemValue] = form;
	}
};

constexpr std::uint32_t kMap = 0x100;
constexpr std::uint32_t kTable = 0x200;  // 4 buckets

// Bucket 0: an item chain of two (the same storage; a copy). Bucket 1 empty. Bucket 2: a stale key.
// Bucket 3: a key that cannot be read, then a form that is gone.
Port Map() {
	Port p;
	p.words[kMap + ek::kHashSize] = 4;
	p.words[kMap + ek::kTable] = kTable;
	p.words[kMap + ek::kCount] = 5;
	p.words[kTable + 0] = 0x1000;
	p.words[kTable + 8] = 0x1200;
	p.words[kTable + 12] = 0x1300;
	p.Form(0xF1, 0x00012345, 0x5000, "Kvatch");
	p.Item(0x1000, 0x1100, 0x5000, 0xF1);  // the key is the form's own storage
	p.Form(0xF2, 0x00000001, 0x5100, "GameYear");
	p.texts[0x6100] = "GameYear";
	p.Item(0x1100, 0, 0x6100, 0xF2);  // a literal with the same text
	p.Form(0xF3, 0x01000ABC, 0x5200, "NewName");
	p.texts[0x6200] = "OldName";
	p.Item(0x1200, 0, 0x6200, 0xF3);  // the form's editor ID changed since
	p.Form(0xF4, 0x00000777, 0x5300, "Cell");
	p.Item(0x1300, 0x1310, 0x6300, 0xF4);  // the key's memory is gone
	p.formIds[0xF5] = 0x00000888;          // readable, but the form table has another form under its id
	p.byId[0x00000888] = 0xF6;
	p.Item(0x1310, 0, 0x6400, 0xF5);
	return p;
}

}  // namespace

int main() {
	Section("Each key against its form now");
	{
		const Port p = Map();
		const ek::Result r = ek::Walk(p, kMap);
		Check(r.buckets == 4 && r.items == 5 && r.mapCount == 5 && !r.cut, "four buckets, five items, as the map counts");
		Check(r.same == 1 && r.copy == 1, "one key the form's own storage, one a copy of the same text");
		Check(r.stale == 1 && r.unreadable == 1 && r.formGone == 1 && r.Problems() == 3, "one stale, one unreadable, one form gone");
		Check(r.firstCount == 3, "the three problems named");
		Check(r.first[0].kind == ek::Key::kStale && r.first[0].form == 0xF3 && r.first[0].formId == 0x01000ABC, "the stale key's form and id");
		Check(r.first[1].kind == ek::Key::kUnreadable && r.first[1].formId == 0x00000777, "the unreadable key's form id");
		Check(r.first[2].kind == ek::Key::kFormGone && r.first[2].form == 0xF5 && r.first[2].formId == 0x00000888, "the gone form");
	}

	Section("A form whose memory cannot be read at all is gone, with no id");
	{
		Port p = Map();
		p.formIds.erase(0xF5);
		const ek::Result r = ek::Walk(p, kMap);
		Check(r.formGone == 1 && r.first[2].formId == 0, "gone, id unknown");
	}

	Section("No map, no table, an empty map");
	{
		Port none;
		Check(ek::Walk(none, kMap).items == 0 && ek::Walk(none, 0).buckets == 0, "nothing walked");
		Port empty;
		empty.words[kMap + ek::kHashSize] = 4;
		empty.words[kMap + ek::kTable] = kTable;
		const ek::Result r = ek::Walk(empty, kMap);
		Check(r.buckets == 4 && r.items == 0 && r.Problems() == 0, "four empty buckets");
	}

	Section("A broken map: a chain that loops, a hash size beyond reason");
	{
		Port p = Map();
		p.Item(0x1100, 0x1000, 0x6100, 0xF2);  // bucket 0 loops
		const ek::Result r = ek::Walk(p, kMap);
		Check(r.cut, "cut");
		Port big = Map();
		big.words[kMap + ek::kHashSize] = ek::kMostBuckets + 1;
		const ek::Result b = ek::Walk(big, kMap);
		Check(b.cut && b.items == 0, "not walked");
	}

	Section("More problems than the names kept: all counted");
	{
		Port p;
		p.words[kMap + ek::kHashSize] = 1;
		p.words[kMap + ek::kTable] = kTable;
		std::uint32_t next = 0;
		for (std::uint32_t i = 0; i < ek::kFirst + 3; ++i) {
			const std::uint32_t item = 0x9000 + i * 0x10;
			p.Item(item, next, 0x7000 + i, 0xA000 + i);  // forms gone
			next = item;
		}
		p.words[kTable] = next;
		const ek::Result r = ek::Walk(p, kMap);
		Check(r.formGone == ek::kFirst + 3 && r.firstCount == ek::kFirst, "all counted, the first named");
	}

	Section("The names and the line");
	{
		Check(std::string(ek::KeyName(ek::Key::kStale)) == "stale" && std::string(ek::KeyName(ek::Key::kFormGone)) == "form gone" &&
		          std::string(ek::KeyName(ek::Key::kUnreadable)) == "unreadable",
		      "the kinds");
		const ek::Result r = ek::Walk(Map(), kMap);
		char line[384];
		ek::FormatResult(r, "the main menu", 1.25, line, sizeof(line));
		const std::string s(line);
		Check(s.find("editor ID keys at the main menu") != std::string::npos && s.find("5 keys in 4 buckets") != std::string::npos &&
		          s.find("1 stale, 1 unreadable, 1 form gone") != std::string::npos && s.find("1.25 ms") != std::string::npos,
		      "where, counts and the time it took");
	}

	Section("When the probe runs");
	{
		ek::Schedule s(0);
		Check(s.Due(false, 0.0), "the first step: the main menu");
		Check(!s.Due(false, 1.0) && !s.Due(false, 500.0), "then not, while no game is loaded");
		Check(s.Due(true, 501.0), "the first step with the player in a cell: after the load");
		Check(!s.Due(true, 502.0) && !s.Due(true, 5000.0), "then not again without a period");
		Check(!s.Due(false, 5001.0) && s.Due(true, 5002.0), "back at the main menu and loaded again: again");
		ek::Schedule every(60);
		Check(every.Due(false, 0.0) && every.Due(true, 10.0), "main menu, then the load");
		Check(!every.Due(true, 69.0) && every.Due(true, 70.0) && !every.Due(true, 71.0), "then every 60 seconds");
	}

	return Failures();
}
