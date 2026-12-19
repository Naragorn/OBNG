#include "ShaderReplacer.h"

#include <windows.h>

namespace obng::plugin {

namespace {

// Every fork of Oblivion Reloaded ships under this name (TESReloaded10, E3; read in their sources and E3's archive).
constexpr const char* kReplacers[] = {"OblivionReloaded.dll"};

}  // namespace

const char* ShaderReplacerLoaded() {
	for (const char* name : kReplacers) {
		if (GetModuleHandleA(name) != nullptr) {
			return name;
		}
	}
	return nullptr;
}

bool ShaderReplacerCameLate(int& state, LogFn log, const char* route) {
	if (state < 0) {
		const char* const replacer = ShaderReplacerLoaded();
		state = replacer != nullptr ? 1 : 0;
		if (replacer != nullptr && log != nullptr) {
			log("%s - off from here: %s is loaded (after OBNG) and draws with lighting programs of its own in place of the game's", route,
			    replacer);
		}
	}
	return state == 1;
}

}  // namespace obng::plugin
