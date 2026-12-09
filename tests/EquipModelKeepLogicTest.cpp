// Which equipment models are kept, and the list's file (src/engine/loading/EquipModelKeepLogic.h).
#include <cstring>
#include <string>

#include "Check.h"
#include "engine/loading/EquipModelKeepLogic.h"

using namespace obng::engine::loading::equip_model_keep;

int main() {
	Section("A load is kept when BipedAnim asked on the main thread and it was slow");
	List list;
	Check(Keeps(list, 0x0047A41A, true, 12.0, "Lights\\Torch02.NIF"), "the torch's attach, 12 ms");
	Check(Keeps(list, 0x004798FA, true, 1.0, "a.nif") && Keeps(list, 0x0047A086, true, 3.0, "a.nif") && Keeps(list, 0x0047BF3E, true, 3.0, "a.nif"),
	      "the weapon's, the shield's and the parts' loads");
	Check(!Keeps(list, 0x0047A41A, true, 0.9, "a.nif"), "not a hit in the model map");
	Check(!Keeps(list, 0x0047A41A, false, 12.0, "a.nif"), "not on another thread");
	Check(!Keeps(list, 0x00590A06, true, 12.0, "a.nif") && !Keeps(list, 0x00477E8F, true, 12.0, "a.nif") && !Keeps(list, 0x0047C600, true, 12.0, "a.nif"),
	      "not from a menu's code, nor from before or behind BipedAnim's");
	Check(!Keeps(list, 0x0047A41A, true, 12.0, nullptr), "not without a path");

	Section("The list");
	Check(list.Add("Lights\\Torch02.NIF", false, 0, true) && list.Size() == 1, "added");
	Check(!list.Add("lights/torch02.nif", false, 0, true) && list.Size() == 1, "the same file in another spelling is there already");
	Check(!Keeps(list, 0x0047A41A, true, 12.0, "LIGHTS\\TORCH02.NIF"), "and is not kept twice");
	Check(!list.Add("", false, 0, true) && !list.Add(nullptr, false, 0, true) && !list.Add("a\nb.nif", false, 0, true), "no empty path, none with a line break");
	const std::string longPath(kPathSize, 'x');
	Check(!list.Add(longPath.c_str(), false, 0, true), "none that does not fit");
	for (std::size_t i = 1; i < kMostKept; ++i) {
		list.Add(("m" + std::to_string(i) + ".nif").c_str(), i % 2 == 0, static_cast<std::uint32_t>(i % 3), true);
	}
	Check(list.Size() == kMostKept && SamePath(list.At(0).path, "Lights\\Torch02.NIF"), "full at the most");
	Check(list.Add("new.nif", true, 2, false) && list.Size() == kMostKept && SamePath(list.At(0).path, "m1.nif")
	          && SamePath(list.At(kMostKept - 1).path, "new.nif") && !list.Has("Lights\\Torch02.NIF"),
	      "one more drops the oldest");
	Check(list.At(kMostKept - 1).marker == 1 && list.At(kMostKept - 1).lodMult == 2 && list.At(kMostKept - 1).prepare == 0, "the load's arguments kept");

	Section("The file: written and read back");
	std::string text;
	for (std::size_t i = 0; i < list.Size(); ++i) {
		char line[kPathSize + 32];
		Check(FormatLine(list.At(i), line, sizeof(line)) > 0, "a line");
		text += line;
	}
	List back;
	Check(Parse(text.c_str(), back) == kMostKept && back.Size() == kMostKept, "every line taken");
	bool same = true;
	for (std::size_t i = 0; i < list.Size(); ++i) {
		same = same && SamePath(list.At(i).path, back.At(i).path) && list.At(i).marker == back.At(i).marker && list.At(i).lodMult == back.At(i).lodMult
		       && list.At(i).prepare == back.At(i).prepare;
	}
	Check(same, "the same models in the same order with the same arguments");

	Section("The file: lines of another shape are left out");
	List odd;
	Check(Parse("0 0 1 Lights\\Torch02.NIF\r\nnonsense\r\n\r\n2 0 1 bad marker.nif\n0 99 1 bad lod.nif\n1 4 0 Weapons\\Iron\\Long Sword.NIF", odd) == 2, "two good lines of six");
	Check(odd.Size() == 2 && SamePath(odd.At(1).path, "Weapons\\Iron\\Long Sword.NIF") && odd.At(1).marker == 1 && odd.At(1).lodMult == 4,
	      "a path with a blank, the last line without a line end");
	Check(Parse("", odd) == 0 && Parse(nullptr, odd) == 0, "nothing from an empty text");
	return Failures();
}
