// Every flow of the equip's second reload left out (src/engine/animation/EquipReloadOnceLogic.h).

#include "Check.h"
#include "engine/animation/EquipReloadOnceLogic.h"

using namespace obng::engine::animation::equip_reload_once;

namespace {

// A print of a small scene: two sequences and the named objects given.
Print PrintOf(std::uint32_t firstObject, const char* secondName, std::uint32_t sequence = 0x500) {
	Print print;
	const std::uint8_t bytes[4] = {1, 2, 3, 4};
	MixBytes(print, bytes, sizeof(bytes));
	MixSequence(print, sequence);
	MixSequence(print, 0);
	MixObject(print, firstObject, "Bip01");
	MixObject(print, 0x200, secondName);
	return print;
}

void Modes() {
	Section("The INI value picks the mode");
	Check(ModeOf(0) == Mode::Off && ModeOf(1) == Mode::Route && ModeOf(2) == Mode::Check, "0 off, 1 route, 2 check");
	Check(ModeOf(7) == Mode::Off && ModeOf(-1) == Mode::Off, "anything else is off");
	Check(Shipped() == 0, "off when OBNG.ini has no key");
}

void Prints() {
	Section("A print tells what a reload works on apart");
	Check(Same(PrintOf(0x100, "Bow"), PrintOf(0x100, "Bow")), "the same scene prints the same");
	Check(!Same(PrintOf(0x100, "Bow"), PrintOf(0x104, "Bow")), "another object at the same place prints differently");
	Check(!Same(PrintOf(0x100, "Bow"), PrintOf(0x100, "Bot")), "another name prints differently");
	Check(!Same(PrintOf(0x100, "Bow"), PrintOf(0x100, nullptr)), "a name gone prints differently");
	Check(!Same(PrintOf(0x100, "Bow"), PrintOf(0x100, "Bow", 0x504)), "another sequence prints differently");
	Print fewer = PrintOf(0x100, "Bow"), more = PrintOf(0x100, "Bow");
	MixObject(more, 0x300, "Quiver");
	Check(!Same(fewer, more) && more.objects == fewer.objects + 1, "an object more prints differently and is counted");
	Print a, b;
	MixObject(a, 1, "ab");
	MixObject(a, 2, "c");
	MixObject(b, 1, "a");
	MixObject(b, 2, "bc");
	Check(!Same(a, b), "names do not run into each other");
}

void OutsideAnEquip() {
	Section("Outside an AddWornItem call every reload runs and nothing is kept");
	Scope scope;
	const Print print = PrintOf(0x100, "Bow");
	Check(StepOf(scope, 0xA0, false, true, print) == Step::Run, "the first reload runs");
	Ran(scope, 0xA0, false, true, print);
	Check(scope.count == 0, "its print is not kept");
	Check(StepOf(scope, 0xA0, false, true, print) == Step::Run, "the same reload again runs");
}

void TheBowCase() {
	Section("Inside one equip the second reload of an unchanged animation is left out");
	Scope scope;
	const Print print = PrintOf(0x100, "Bip01 Weapon");
	Begin(scope);
	Check(StepOf(scope, 0xA0, false, true, print) == Step::Run, "the reload under RemoveWeapon runs");
	Ran(scope, 0xA0, false, true, print);
	Check(StepOf(scope, 0xA0, false, true, print) == Step::LeaveOut, "AddWornItem's own reload is left out");
	Check(StepOf(scope, 0xA0, false, true, print) == Step::LeaveOut, "and a third one too");
	Check(StepOf(scope, 0xB0, false, true, print) == Step::Run, "another animation's reload runs");
	End(scope);
	Check(scope.count == 0 && scope.depth == 0, "the equip's end forgets the print");
	Check(StepOf(scope, 0xA0, false, true, print) == Step::Run, "after the equip the reload runs again");
}

void SomethingMoved() {
	Section("A reload runs when anything moved since the last one");
	Scope scope;
	Begin(scope);
	Ran(scope, 0xA0, false, true, PrintOf(0x100, "Bow"));
	Check(StepOf(scope, 0xA0, false, true, PrintOf(0x100, nullptr)) == Step::Run, "an object's name gone: runs");
	Check(StepOf(scope, 0xA0, false, true, PrintOf(0x100, "Bow", 0x504)) == Step::Run, "another sequence: runs");
	Ran(scope, 0xA0, false, true, PrintOf(0x100, nullptr));
	Check(scope.count == 1, "the new print replaces the old one");
	Check(StepOf(scope, 0xA0, false, true, PrintOf(0x100, nullptr)) == Step::LeaveOut, "and is what the next reload is held against");
	Check(StepOf(scope, 0xA0, false, true, PrintOf(0x100, "Bow")) == Step::Run, "the older print no longer counts");
	End(scope);
}

void NeverLeftOut() {
	Section("What is never left out");
	Scope scope;
	const Print print = PrintOf(0x100, "Bow");
	Begin(scope);
	Ran(scope, 0xA0, false, true, print);
	Check(StepOf(scope, 0xA0, true, true, print) == Step::Run, "a reload that stores the targets");
	Check(StepOf(scope, 0xA0, false, false, print) == Step::Run, "a reload whose print could not be taken");
	Check(StepOf(scope, 0, false, true, print) == Step::Run, "no animation");
	Ran(scope, 0xA0, true, true, print);
	Check(scope.count == 0, "a storing reload takes the kept print away");
	Check(StepOf(scope, 0xA0, false, true, print) == Step::Run, "so the next reload runs");
	Ran(scope, 0xA0, false, true, print);
	Ran(scope, 0xA0, false, false, print);
	Check(scope.count == 0, "a print that could not be taken after a reload takes the kept one away");
	End(scope);
}

void Nesting() {
	Section("An equip inside an equip keeps the outer one's prints");
	Scope scope;
	const Print print = PrintOf(0x100, "Bow");
	Begin(scope);
	Ran(scope, 0xA0, false, true, print);
	Begin(scope);
	Check(StepOf(scope, 0xA0, false, true, print) == Step::LeaveOut, "the inner equip sees the outer one's print");
	End(scope);
	Check(scope.depth == 1 && scope.count == 1, "the inner end keeps it");
	End(scope);
	Check(scope.count == 0, "the outer end forgets it");
	End(scope);
	Check(scope.depth == 0, "an end too many does nothing");
}

void TableFull() {
	Section("More animations than the table holds");
	Scope scope;
	const Print print = PrintOf(0x100, "Bow");
	Begin(scope);
	for (std::uint32_t i = 0; i < kKeptAtMost; ++i) {
		Ran(scope, 0xA0 + i, false, true, print);
	}
	Ran(scope, 0xF0, false, true, print);
	Check(scope.count == kKeptAtMost, "the fifth is not kept");
	Check(StepOf(scope, 0xF0, false, true, print) == Step::Run, "so its next reload runs");
	Check(StepOf(scope, 0xA0 + 3, false, true, print) == Step::LeaveOut, "the kept ones still count");
	Ran(scope, 0xA0, true, true, print);
	Check(scope.count == kKeptAtMost - 1, "a storing reload frees a place");
	Check(StepOf(scope, 0xA0 + 3, false, true, print) == Step::LeaveOut, "the one moved into the freed place still counts");
	End(scope);
}

}  // namespace

int main() {
	Modes();
	Prints();
	OutsideAnEquip();
	TheBowCase();
	SomethingMoved();
	NeverLeftOut();
	Nesting();
	TableFull();
	return Failures();
}
