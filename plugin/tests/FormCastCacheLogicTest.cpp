// [Route] FormCastCache (plugin/src/FormCastCacheLogic.h): the shape of a vtable's casts and how it fills a
// collection, which vtables may be cached, which route a call takes in each mode, the table, the summary.

#include "Check.h"
#include "FormCastCacheLogic.h"

#include <string>

namespace fcc = obng::plugin::form_cast_cache;
using fcc::Handle;
using obng::plugin::startup_mode::Mode;

namespace {

// A form at `form` whose casts land at fixed offsets: some null, some at +0, some at a base subobject, one below.
void Cast(Handle form, Handle* out) {
	out[0] = form;
	for (std::size_t i = 1; i < fcc::kSlots; ++i) {
		switch (i % 4) {
			case 0: out[i] = 0; break;
			case 1: out[i] = form; break;
			case 2: out[i] = form + static_cast<Handle>(i * 8); break;
			default: out[i] = form - 4; break;  // a base placed before the form's own address
		}
	}
}

}  // namespace

int main() {
	Section("A shape taken from one form fills any other form of the same vtable");
	{
		Handle first[fcc::kSlots];
		Cast(0x01000000, first);
		const fcc::Shape shape = fcc::ShapeOf(0x01000000, first);
		Handle other[fcc::kSlots];
		Handle expected[fcc::kSlots];
		fcc::Fill(shape, 0x02345670, other);
		Cast(0x02345670, expected);
		Check(fcc::FirstDifference(other, expected) == fcc::kSlots, "the same 26 slots as the casts would give");
		Check(other[0] == 0x02345670, "slot 0 is the form");
		Check(other[4] == 0 && other[8] == 0, "a null cast stays null");
		Check(other[5] == 0x02345670 && other[6] == 0x02345670 + 48 && other[7] == 0x02345670 - 4, "at +0, at a base, below the form");
		Check(shape.nullMask == (1u << 4 | 1u << 8 | 1u << 12 | 1u << 16 | 1u << 20 | 1u << 24), "the null mask: slots 4, 8, ... 24");
	}

	Section("A form low in memory: an offset that wraps still lands right (32-bit)");
	{
		Handle first[fcc::kSlots];
		Cast(0x00000100, first);
		const fcc::Shape shape = fcc::ShapeOf(0x00000100, first);
		Handle out[fcc::kSlots];
		Handle expected[fcc::kSlots];
		fcc::Fill(shape, 0xFFFFFF00, out);  // the base before the form crosses the top of the address space
		Cast(0xFFFFFF00, expected);
		Check(fcc::FirstDifference(out, expected) == fcc::kSlots, "the same as the casts");
	}

	Section("An all-null cast set and a collection of only the form");
	{
		Handle first[fcc::kSlots] = {0x500};
		const fcc::Shape shape = fcc::ShapeOf(0x500, first);
		Handle out[fcc::kSlots];
		fcc::Fill(shape, 0x900, out);
		bool clear = out[0] == 0x900;
		for (std::size_t i = 1; i < fcc::kSlots; ++i) {
			clear = clear && out[i] == 0;
		}
		Check(clear && shape.nullMask == 0x3FFFFFEu, "slot 0 the form, 25 null");
	}

	Section("Two collections compared");
	{
		Handle a[fcc::kSlots], b[fcc::kSlots];
		Cast(0x1000, a);
		Cast(0x1000, b);
		Check(fcc::FirstDifference(a, b) == fcc::kSlots, "the same: kSlots");
		b[17] += 4;
		Check(fcc::FirstDifference(a, b) == 17, "the first slot that differs");
		b[0] = 0;
		Check(fcc::FirstDifference(a, b) == 0, "slot 0 counts too");
	}

	Section("Which vtables may be cached: no virtual inheritance in the hierarchy");
	{
		Check(fcc::Cacheable(0), "attributes 0: single inheritance");
		Check(fcc::Cacheable(1), "bit 0: multiple inheritance, still fixed offsets");
		Check(!fcc::Cacheable(2), "bit 1: virtual inheritance");
		Check(!fcc::Cacheable(3), "multiple and virtual");
		Check(fcc::Cacheable(4), "bit 2: ambiguous (the cast answers null, the same every time)");
		Check(!fcc::Cacheable(6) && !fcc::Cacheable(7), "virtual with ambiguous");
	}

	Section("An address in the game's image");
	{
		Check(fcc::InImage(0x00400000, 0x00400000, 0x00B55000), "the first byte");
		Check(fcc::InImage(0x00B54FFF, 0x00400000, 0x00B55000), "the last byte");
		Check(!fcc::InImage(0x00B55000, 0x00400000, 0x00B55000), "the end is outside");
		Check(!fcc::InImage(0x003FFFFF, 0x00400000, 0x00B55000), "before");
		Check(!fcc::InImage(0, 0x00400000, 0x00B55000), "null");
	}

	Section("The route of a call, every mode and every situation");
	{
		using fcc::Route;
		const bool both[] = {false, true};
		for (const Mode mode : {Mode::Off, Mode::Observe}) {
			bool always = true;
			for (const bool nul : both) {
				for (const bool cached : both) {
					for (const bool usable : both) {
						always = always && fcc::Choose(mode, nul, cached, usable) == Route::Original;
					}
				}
			}
			Check(always, mode == Mode::Off ? "off: the game's function always" : "observe: the game's function always");
		}
		Check(fcc::Choose(Mode::On, true, true, true) == Route::Original, "on, a null form: the game's function (it answers null casts)");
		Check(fcc::Choose(Mode::On, false, false, false) == Route::Original, "on, not cached, not usable: the game's function, nothing learned");
		Check(fcc::Choose(Mode::On, false, false, true) == Route::OriginalAndLearn, "on, not cached, usable: the game's function, then learned");
		Check(fcc::Choose(Mode::On, false, true, true) == Route::Cache && fcc::Choose(Mode::On, false, true, false) == Route::Cache,
		      "on, cached: the cache (usable is not asked then)");
		Check(fcc::Choose(Mode::Check, true, true, true) == Route::Original, "check, a null form: the game's");
		Check(fcc::Choose(Mode::Check, false, false, false) == Route::Original, "check, not usable: the game's");
		Check(fcc::Choose(Mode::Check, false, false, true) == Route::OriginalAndLearn, "check, first of a vtable: learn");
		Check(fcc::Choose(Mode::Check, false, true, true) == Route::Check, "check, cached: both, compared");
	}

	Section("The table: find, insert, duplicates, full");
	{
		static fcc::Table table;
		Handle r[fcc::kSlots];
		Cast(0x1000, r);
		const fcc::Shape a = fcc::ShapeOf(0x1000, r);
		Cast(0x2000, r);
		r[3] = 0;
		const fcc::Shape b = fcc::ShapeOf(0x2000, r);
		Check(table.Find(0xA20000) == nullptr && table.Size() == 0, "empty: nothing found");
		Check(table.Insert(0xA20000, a) && table.Find(0xA20000) != nullptr && table.Size() == 1, "inserted and found");
		Check(table.Find(0xA20000)->nullMask == a.nullMask && table.Find(0xA20000)->offset[5] == a.offset[5], "with its shape");
		Check(table.Insert(0xA20000, b) && table.Size() == 1 && table.Find(0xA20000)->nullMask == a.nullMask, "a second insert of the same key keeps the first shape");
		Check(!table.Insert(0, a) && table.Find(0) == nullptr, "key 0 is not a vtable");
		Check(table.Insert(0xA20004, b) && table.Find(0xA20004)->nullMask == b.nullMask && table.Find(0xA20000)->nullMask == a.nullMask, "two keys, two shapes");
		bool all = true;
		std::size_t stored = 2;
		for (Handle k = 0xA30000; k < 0xA30000 + 4 * 600; k += 4) {
			const bool ok = table.Insert(k, a);
			stored += ok ? 1 : 0;
			all = all && (ok == (table.Find(k) != nullptr));
		}
		Check(stored == fcc::Table::kCapacity && table.Size() == fcc::Table::kCapacity, "filled to its capacity, the rest refused");
		Check(all, "what was refused is not found, what was stored is");
		Check(table.Find(0xA20000) != nullptr && table.Find(0xA20004) != nullptr, "the first keys are still there when full");
		Check(table.Find(0xB00000) == nullptr, "a key never inserted is not found, even in a full table");
	}

	Section("The summary line");
	{
		fcc::Counts c;
		c.calls = 50000;
		c.cached = 49900;
		c.learned = 100;
		c.unusable = 3;
		c.compared = 49900;
		c.mismatches = 2;
		c.ticks = 12000;
		c.longest = 500;
		char line[400];
		fcc::FormatSummary(c, "check", 1000.0, line, sizeof(line));
		const std::string t(line);
		Check(t.find("Route: form cast cache (check) - 50000 calls") == 0, "mode and calls");
		Check(t.find("49900 from the cache (99.8 %)") != std::string::npos && t.find("100 vtables learned") != std::string::npos &&
		          t.find("3 left to the game") != std::string::npos,
		      "cache, learned, unusable");
		Check(t.find("compared 49900, other slots 2") != std::string::npos, "compared");
		Check(t.find("12.00 ms in all (the longest 0.50 ms)") != std::string::npos, "times");
		fcc::FormatSummary(fcc::Counts{}, "on", 0.0, line, sizeof(line));
		Check(std::string(line).find("0 calls") != std::string::npos && std::string(line).find("(0.0 %)") != std::string::npos, "empty: no division by zero");
	}
	return Failures();
}
