#pragma once

// A placed object that a plugin deletes, hidden instead ([Route] DeletedReferences): what TES4Edit's "undelete and
// disable references" does to the file, done while the game loads. Which records, and when.
//
// The game reads every record at the start except the masters' temporary references: those come with their cell, and
// one that exists by then is passed over. A deleted record is empty. When its object exists, the game takes all its
// extra data (a door's other side); when it does not, an object without a base stands in for it.

#include <cstdint>
#include <unordered_set>

namespace obng::plugin::deleted {

constexpr std::uint32_t kDeleted = 0x20, kDisabled = 0x800;

constexpr std::uint32_t Tag(const char (&t)[5]) {
	return static_cast<std::uint32_t>(static_cast<std::uint8_t>(t[0])) | static_cast<std::uint32_t>(static_cast<std::uint8_t>(t[1])) << 8 |
	       static_cast<std::uint32_t>(static_cast<std::uint8_t>(t[2])) << 16 | static_cast<std::uint32_t>(static_cast<std::uint8_t>(t[3])) << 24;
}
constexpr std::uint32_t kObject = Tag("REFR"), kNpc = Tag("ACHR"), kCreature = Tag("ACRE");

struct Record {
	std::uint32_t tag, flags, form;
};

// The object of that form id as it is before the record is read.
enum class Now { Missing, There, Deleted };

enum class Act {
	Game,    // the record goes to the game as it is
	Pass,    // not read: the object comes later, from its own plugin
	Hide,    // the object stays and is disabled; the record is not read
	Hidden,  // the record is read, and its object is disabled
};

class Held {
public:
	// atStart: the pass over all plugins in their order, where the last one wins. Everywhere else (a cell's
	// temporary references, an object put back for a savegame) the record is read again and nothing new is learned.
	Act Decide(const Record& r, Now now, bool atStart) {
		if ((r.tag != kObject && r.tag != kNpc && r.tag != kCreature) || !r.form) return Act::Game;
		const bool gone = r.flags & kDeleted;
		if (!atStart) {
			if (!forms_.contains(r.form)) return Act::Game;
			return gone ? Act::Pass : Act::Hidden;
		}
		if (!gone) {
			forms_.erase(r.form);  // a later plugin brings it back
			return Act::Game;
		}
		// An actor that exists is in the game's process lists already; it stays with the game's way.
		if (now == Now::Deleted || (now == Now::There && r.tag != kObject)) {
			forms_.erase(r.form);
			return Act::Game;
		}
		forms_.insert(r.form);
		return now == Now::There ? Act::Hide : Act::Pass;
	}
	std::size_t Size() const { return forms_.size(); }

private:
	std::unordered_set<std::uint32_t> forms_;
};

}  // namespace obng::plugin::deleted
