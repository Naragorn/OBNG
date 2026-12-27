#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include "ShadowTimeInfo.h"

namespace obng::plugin {
// Another route that needs the bytes of some models as the game gets them. Asked and told on the thread that loads.
struct ModelBytesKeeper {
	bool (*wants)(std::string_view name) = nullptr;
	void (*keep)(std::string_view name, const std::vector<std::uint8_t>& bytes) = nullptr;
};
// Whether the load call is ours, which the keeper needs.
bool InstallMeshMerge(const char* iniPath, LogFn log, ModelBytesKeeper keeper = {});
void LogMeshMerge();
}  // namespace obng::plugin
