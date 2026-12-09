// The archives' file name tables kept (src/engine/io/ArchiveNamesKeepLogic.h).
#include "Check.h"
#include "engine/io/ArchiveNamesKeepLogic.h"

using namespace obng::engine::io::archive_names_keep;

int main() {
	Section("The game's rule");
	Check(!Retained(false, 1) && Retained(true, 1), "the setting 1: the archive's own wish");
	Check(!Retained(true, 0) && !Retained(false, 0), "0: never");
	Check(Retained(false, 2) && Retained(false, -1), "anything else: always");

	Section("The setting the cleanup runs with");
	Check(SettingFor(1) == 2 && Retained(false, SettingFor(1)), "the default becomes always");
	Check(SettingFor(0) == 0 && SettingFor(2) == 2 && SettingFor(7) == 7, "a value set otherwise is left");
	return Failures();
}
