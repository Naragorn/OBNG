#include "Check.h"
#include "engine/loading/BodyJoinLogic.h"

namespace {
using namespace obng::engine::loading::bodyjoin;
const std::string folder = "Creatures\\Zombie\\";
const std::vector<std::string_view> files{"Head01.nif", "Arm01.NIF", "Leg01.nif"};

void Names() {
	Section("Names");
	Check(Normal("Data\\Meshes\\Creatures/Zombie\\Head01.NIF") == "creatures\\zombie\\head01.nif", "every way to write a file is one");
	Looks looks;
	auto* look = looks.Ask(folder, files);
	Check(look && look == looks.Ask("creatures/zombie/", files), "the same list is the same look");
	Check(look == looks.Named("Meshes\\" + look->name), "found by the name the loader asks for");
	Check(!looks.Named("meshes\\creatures\\zombie\\head01.nif"), "a file is no look");
	const std::vector<std::string_view> other{"Arm01.nif", "Head01.nif", "Leg01.nif"};
	Check(looks.Ask(folder, other) != look, "another order is another look");
	Check(looks.Wants("meshes\\creatures\\zombie\\ARM01.nif") && !looks.Wants("meshes\\creatures\\zombie\\arm02.nif"), "only files of looks are wanted");
}

void Refusals() {
	Section("Lists that cannot be joined");
	Looks looks({1024, 1});
	Check(!looks.Ask(folder, {}) && !looks.Ask(folder, {"Body.nif"}), "nothing to join");
	Check(!looks.Ask(folder, {"A.nif", "a.NIF"}), "the same part twice");
	Check(looks.Ask(folder, files) && !looks.Ask(folder, {"A.nif", "B.nif"}), "no more looks than the limit");
	Check(looks.Ask(folder, files) != nullptr, "a known one is still there");
}

void Keeping() {
	Section("Part files kept");
	Looks looks({100, 8});
	auto* look = looks.Ask(folder, files);
	looks.Keep("meshes\\creatures\\zombie\\head01.nif", Bytes(40, 1));
	looks.Keep("meshes\\creatures\\zombie\\arm01.nif", Bytes(30, 2));
	Check(looks.Parts(*look).empty(), "a part is missing");
	looks.Keep("meshes\\creatures\\zombie\\leg01.nif", Bytes(30, 3));
	const auto parts = looks.Parts(*look);
	Check(parts.size() == 3 && parts[0]->front() == 1 && parts[2]->front() == 3, "all three, in the order of the list");
	looks.Keep("meshes\\creatures\\zombie\\arm01.nif", Bytes(20, 4));
	Check(looks.KeptBytes() == 90 && looks.Parts(*look)[1]->front() == 4, "read again, the newer one counts");
	looks.Keep("x.nif", Bytes(50, 5));
	Check(looks.KeptBytes() == 100 && looks.Parts(*look).empty(), "over the limit the oldest go");
	Check(parts[0]->size() == 40, "bytes in use stay alive");
	looks.Keep("huge.nif", Bytes(101, 6));
	Check(looks.KeptBytes() == 100, "a file over the limit is not kept");
}

std::vector<Hand> Run(const Look* look, bool there, unsigned& asked, std::vector<std::string> paths) {
	Walk walk;
	walk.Begin(look);
	std::vector<Hand> out;
	for (const auto& p : paths) {
		auto hand = walk.Next(p);
		if (hand == Hand::Joined && (++asked, !there)) { walk.Failed(); hand = Hand::Original; }
		out.push_back(hand);
	}
	return out;
}

void Walking() {
	Section("A creature put together");
	Looks looks;
	auto* look = looks.Ask(folder, files);
	const std::vector<std::string> paths{folder + "Head01.nif", folder + "Arm01.nif", folder + "Leg01.nif"};
	const std::vector<Hand> parts(3, Hand::Original);
	unsigned asked = 0;
	Check(Run(nullptr, true, asked, paths) == parts && Run(look, true, asked, paths) == parts && !asked, "no look, or not made yet: the parts");
	look->state = State::Ready;
	look->covered = {false, true, true};
	Check(Run(look, true, asked, paths) == std::vector{Hand::Original, Hand::Joined, Hand::Nothing} && asked == 1, "once for all it covers");
	Check(Run(look, false, asked, paths) == parts && asked == 2, "gone from the map: all parts, asked once");
	auto swapped = paths;
	std::swap(swapped[0], swapped[1]);
	Check(Run(look, true, asked, swapped) == parts, "another list than the look's: the parts");
	auto longer = paths;
	longer.push_back(folder + "Extra.nif");
	Check(Run(look, true, asked, longer).back() == Hand::Original, "a part past the list is its own");
	look->state = State::Refused;
	Check(Run(look, true, asked, paths) == parts, "refused: the parts");
	look->state = State::Wanted;
	Walk walk;
	walk.Begin(look);
	Check(walk.Next(paths[0]) == Hand::Original && !walk.Without(), "not made yet");
	look->state = State::Ready;
	Check(walk.Next(paths[1]) == Hand::Original && walk.Next(paths[2]) == Hand::Original, "ready in the middle: too late for this creature");
	Check(walk.Without(), "it went without, the model is worth asking for");
	walk.Begin(look);
	for (const auto& p : paths) walk.Next(p);
	Check(!walk.Without(), "it has the model");
	walk.Begin(look);
	walk.Next(paths[0]); walk.Next(paths[1]); walk.Failed(); walk.Next(paths[2]);
	Check(walk.Without(), "made once, gone since: asked for again");
	walk.Begin(look);
	for (const auto& p : swapped) walk.Next(p);
	Check(!walk.Without(), "not this look's list: nothing to ask for");
}

void Holding() {
	Section("References that hold a joined model");
	Holders held;
	held.Take(1, "a"); held.Take(1, "a"); held.Take(1, "b"); held.Take(2, "a");
	Check(held.Release(1) == Holders::Held{{"a", 2}, {"b", 1}}, "all it took, however often");
	Check(held.Release(1).empty() && held.Release(3).empty(), "nothing twice, nothing for a stranger");
	Check(held.Count() == 1, "the other one still holds");
}
}  // namespace

int main() {
	Names();
	Refusals();
	Keeping();
	Walking();
	Holding();
	return Failures();
}
