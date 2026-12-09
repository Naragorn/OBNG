// A module's import slot (src/engine/io/ImportSlotLogic.h), over an image built here.
#include <cstdint>
#include <cstring>
#include <vector>

#include "Check.h"
#include "engine/io/ImportSlotLogic.h"

using namespace obng::engine::io::import_slot;

namespace {

void Put32(std::vector<std::uint8_t>& image, std::size_t at, std::uint32_t value) {
	std::memcpy(image.data() + at, &value, 4);
}

void PutText(std::vector<std::uint8_t>& image, std::size_t at, const char* text) {
	std::memcpy(image.data() + at, text, std::strlen(text) + 1);
}

// A PE32 image with two import descriptors: user32 (MessageBoxA) and KERNEL32 (one by number, WriteFile,
// FlushFileBuffers). withLookup = false leaves the lookup table out, as some linkers do.
std::vector<std::uint8_t> Image(bool withLookup) {
	std::vector<std::uint8_t> image(0x1000, 0);
	image[0] = 'M';
	image[1] = 'Z';
	Put32(image, 0x3C, 0x80);
	Put32(image, 0x80, 0x00004550);
	image[0x80 + 24] = 0x0B;
	image[0x80 + 25] = 0x01;
	Put32(image, 0x80 + 24 + 92, 16);
	Put32(image, 0x80 + 24 + 96 + 8, 0x200);  // the import directory
	// Descriptors at 0x200.
	Put32(image, 0x200 + 0, withLookup ? 0x300 : 0);
	Put32(image, 0x200 + 12, 0x400);
	Put32(image, 0x200 + 16, 0x340);
	Put32(image, 0x214 + 0, withLookup ? 0x380 : 0);
	Put32(image, 0x214 + 12, 0x410);
	Put32(image, 0x214 + 16, 0x3C0);
	PutText(image, 0x400, "USER32.dll");
	PutText(image, 0x410, "KERNEL32.dll");
	PutText(image, 0x502, "MessageBoxA");
	PutText(image, 0x522, "WriteFile");
	PutText(image, 0x542, "FlushFileBuffers");
	for (std::size_t table : {std::size_t{0x300}, std::size_t{0x340}}) {
		Put32(image, table, 0x500);
	}
	for (std::size_t table : {std::size_t{0x380}, std::size_t{0x3C0}}) {
		Put32(image, table + 0, 0x80000010);  // by number
		Put32(image, table + 4, 0x520);
		Put32(image, table + 8, 0x540);
	}
	return image;
}

}  // namespace

int main() {
	Section("The slot of an import by name");
	const std::vector<std::uint8_t> image = Image(true);
	Check(FindImportSlot(image.data(), image.size(), "kernel32.dll", "FlushFileBuffers") == 0x3C8, "the third entry of KERNEL32's address table");
	Check(FindImportSlot(image.data(), image.size(), "KERNEL32.DLL", "WriteFile") == 0x3C4, "the module's name in any case");
	Check(FindImportSlot(image.data(), image.size(), "user32.dll", "MessageBoxA") == 0x340, "the first module's");
	Check(FindImportSlot(image.data(), image.size(), "kernel32.dll", "flushfilebuffers") == kNotFound, "the function's name as written only");
	Check(FindImportSlot(image.data(), image.size(), "kernel32.dll", "FlushFile") == kNotFound, "not a name's beginning");
	Check(FindImportSlot(image.data(), image.size(), "kernel32.dll", "ReadFile") == kNotFound, "a function not imported");
	Check(FindImportSlot(image.data(), image.size(), "advapi32.dll", "FlushFileBuffers") == kNotFound, "a module not imported");

	Section("Images that are not what they should be");
	const std::vector<std::uint8_t> bare = Image(false);
	Check(FindImportSlot(bare.data(), bare.size(), "kernel32.dll", "FlushFileBuffers") == 0x3C8, "no lookup table: the address table's names");
	std::vector<std::uint8_t> other = image;
	other[0] = 'X';
	Check(FindImportSlot(other.data(), other.size(), "kernel32.dll", "FlushFileBuffers") == kNotFound, "no MZ");
	other = image;
	other[0x80 + 24] = 0x0B;
	other[0x80 + 25] = 0x02;
	Check(FindImportSlot(other.data(), other.size(), "kernel32.dll", "FlushFileBuffers") == kNotFound, "a 64-bit image");
	other = image;
	Put32(other, 0x80 + 24 + 96 + 8, 0);
	Check(FindImportSlot(other.data(), other.size(), "kernel32.dll", "FlushFileBuffers") == kNotFound, "no imports");
	other = image;
	Put32(other, 0x214 + 0, 0xFFFFFF00);
	Check(FindImportSlot(other.data(), other.size(), "kernel32.dll", "FlushFileBuffers") == kNotFound, "a table outside the image");
	Check(FindImportSlot(image.data(), 0x210, "kernel32.dll", "FlushFileBuffers") == kNotFound, "an image cut short");
	other = image;
	Put32(other, 0x3C, 0xFFFFFFF0);
	Check(FindImportSlot(other.data(), other.size(), "kernel32.dll", "FlushFileBuffers") == kNotFound, "a header offset outside the image");

	Section("An OBSE plugin's path");
	Check(IsObsePluginPath("C:\\Games\\Oblivion\\Data\\OBSE\\Plugins\\Some Fixes.dll"), "in the plugins folder");
	Check(IsObsePluginPath("Z:\\home\\x\\Oblivion\\data\\obse\\plugins\\a.dll") && IsObsePluginPath("C:/Oblivion/Data/OBSE/Plugins/a.dll"), "any case, either slash");
	Check(!IsObsePluginPath("C:\\Games\\Oblivion\\obse_1_2_416.dll") && !IsObsePluginPath("C:\\windows\\system32\\kernel32.dll") && !IsObsePluginPath(""),
	      "not the game's or the system's");
	Check(ModeOf(0) == Mode::Off && ModeOf(1) == Mode::Measure && ModeOf(2) == Mode::Skip && ModeOf(3) == Mode::Off, "the modes");
	return Failures();
}
