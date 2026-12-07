#pragma once
// [Probe] EditorIdKeys=0|1: whether a key of the editor-ID map can dangle in 1.2.416 (a probe, no fix).
//
// Read 2026-12-07 in Oblivion.exe 1.2.0.416 (llvm-objdump) and tes4decomp-public (TESShared/TESForm.cpp:1842,
// TESShared/TESDataHandler.cpp:697):
// - TESForm::allFormsByEditorID 0x00B06164 is a BSTCaseInsensitiveStringMap<TESForm*> made with copy = false: the
//   map keeps the key pointer it is given. The data load puts every loaded form but NPCs, creatures and references
//   in with the pointer the form's GetFormEditorID (vtable +0xD4) returns (0x0044F2B0 - 0x0044F2D9: call [edx+D4h],
//   strlen, SetAt(key, form) on 0x00B06164); a few more go in with string literals ("Tamriel", "GameYear", ...).
// - Layout (the lookup 0x0055E000): +0x04 the bucket count (a NiTMapBase), +0x08 the bucket table, +0x0C the
//   count; an item: +0x00 next, +0x04 the key, +0x08 the form.
// - A key dangles if its form's editor ID storage is freed or replaced after the insert, or the form is freed while
//   it stays in the map. Whether that happens in 1.2.416 is unknown; OblivionPerfFix guards the Remastered build's
//   lookups (NameLookupCrashGuard) for it.
//
// The probe walks the map and compares each key with its form now: the same pointer as the form's editor ID
// (fine), another pointer to the same text (a literal or a copy; fine), other text (stale: the form's ID changed
// since and the key may point at freed memory), a key it cannot read (unreadable), or a form that is no longer the
// game's form under its id (form gone). It runs on the main thread at the main menu, at the first update with the
// player in a cell after none (a load), and every EditorIdKeysEvery seconds (0: not). It changes nothing.

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::plugin::editor_id_keys {

constexpr std::uint32_t kHashSize = 0x04;
constexpr std::uint32_t kTable = 0x08;
constexpr std::uint32_t kCount = 0x0C;
constexpr std::uint32_t kItemNext = 0x00;
constexpr std::uint32_t kItemKey = 0x04;
constexpr std::uint32_t kItemValue = 0x08;

constexpr std::uint32_t kMostBuckets = 1u << 20;  // more buckets than this: a broken map, not walked
constexpr std::uint32_t kMostItems = 1u << 20;    // more items than this: a chain that loops; the walk stops
constexpr std::uint32_t kFirst = 16;              // the problems named in the log

enum class Key { kSame, kCopy, kStale, kUnreadable, kFormGone };

constexpr const char* KeyName(Key k) {
	return k == Key::kSame ? "same" : k == Key::kCopy ? "copy" : k == Key::kStale ? "stale" : k == Key::kUnreadable ? "unreadable" : "form gone";
}

struct Entry {
	std::uint32_t form = 0;
	std::uint32_t formId = 0;  // 0 when the form could not be read
	Key kind = Key::kSame;
};

struct Result {
	std::uint32_t buckets = 0;
	std::uint32_t items = 0;
	std::uint32_t mapCount = 0;  // what the map says it holds
	std::uint32_t same = 0;
	std::uint32_t copy = 0;
	std::uint32_t stale = 0;
	std::uint32_t unreadable = 0;
	std::uint32_t formGone = 0;
	bool cut = false;
	Entry first[kFirst];
	std::uint32_t firstCount = 0;
	constexpr std::uint32_t Problems() const { return stale + unreadable + formGone; }
};

// The port's calls: Read(address) -> 32 bits of the map; FormId(form, &id) -> false when the form cannot be read;
// FormById(id) -> the game's form under that id; EditorId(form) -> its editor ID's address now (only called for a
// live form); Text(key, now) -> 1 the same text, 0 other text, -1 the key cannot be read.
template <class Port>
Key Classify(const Port& port, std::uint32_t key, std::uint32_t form, std::uint32_t* formId) {
	*formId = 0;
	if (!port.FormId(form, formId)) {
		return Key::kFormGone;
	}
	if (port.FormById(*formId) != form) {
		return Key::kFormGone;
	}
	const std::uint32_t now = port.EditorId(form);
	if (now == key) {
		return Key::kSame;
	}
	const int text = port.Text(key, now);
	return text < 0 ? Key::kUnreadable : text > 0 ? Key::kCopy : Key::kStale;
}

template <class Port>
Result Walk(const Port& port, std::uint32_t map) {
	Result r;
	if (map == 0) {
		return r;
	}
	const std::uint32_t buckets = port.Read(map + kHashSize);
	const std::uint32_t table = port.Read(map + kTable);
	r.mapCount = port.Read(map + kCount);
	if (buckets > kMostBuckets) {
		r.cut = true;
		return r;
	}
	if (table == 0) {
		return r;
	}
	r.buckets = buckets;
	for (std::uint32_t b = 0; b < buckets; ++b) {
		for (std::uint32_t item = port.Read(table + b * 4); item != 0; item = port.Read(item + kItemNext)) {
			if (r.items == kMostItems) {
				r.cut = true;
				return r;
			}
			++r.items;
			std::uint32_t formId = 0;
			const std::uint32_t form = port.Read(item + kItemValue);
			const Key k = Classify(port, port.Read(item + kItemKey), form, &formId);
			r.same += k == Key::kSame ? 1u : 0u;
			r.copy += k == Key::kCopy ? 1u : 0u;
			r.stale += k == Key::kStale ? 1u : 0u;
			r.unreadable += k == Key::kUnreadable ? 1u : 0u;
			r.formGone += k == Key::kFormGone ? 1u : 0u;
			if (k != Key::kSame && k != Key::kCopy && r.firstCount < kFirst) {
				r.first[r.firstCount++] = Entry{form, formId, k};
			}
		}
	}
	return r;
}

inline int FormatResult(const Result& r, const char* when, double ms, char* out, std::size_t size) {
	return std::snprintf(out, size,
	                     "Probe: editor ID keys at %s - %u keys in %u buckets (the map counts %u)%s: %u the form's own, %u copies, "
	                     "%u stale, %u unreadable, %u form gone (%.2f ms)",
	                     when, r.items, r.buckets, r.mapCount, r.cut ? ", the walk cut" : "", r.same, r.copy, r.stale, r.unreadable,
	                     r.formGone, ms);
}

// When the probe runs, asked at every update step: the first step (the main menu), the first step with the player
// in a cell after one without (a load), and every `everySeconds` after the last run (0: never).
class Schedule {
public:
	explicit Schedule(std::uint32_t everySeconds) : every_(everySeconds) {}

	bool Due(bool hasCell, double seconds) {
		bool due = !started_ || (hasCell && !hadCell_) || (every_ != 0 && seconds - last_ >= static_cast<double>(every_));
		started_ = true;
		hadCell_ = hasCell;
		if (due) {
			last_ = seconds;
		}
		return due;
	}

private:
	std::uint32_t every_;
	bool started_ = false;
	bool hadCell_ = false;
	double last_ = 0.0;
};

}  // namespace obng::plugin::editor_id_keys
