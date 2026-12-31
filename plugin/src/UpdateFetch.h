#pragma once

// Asks GitHub which OBNG release is the latest (GET api.github.com/repos/Naragorn/OBNG/releases/latest; drafts and
// prereleases are never in that answer). Nothing is sent but the request: no settings, no identifiers.

#include <string>

namespace obng::plugin {

struct LatestRelease {
	std::string tag;      // "v0.1.5"; empty when there was no usable answer
	std::string problem;  // then: why, for the log
};

// Blocks for as long as the request takes: for a thread of its own.
LatestRelease FetchLatestRelease();

}  // namespace obng::plugin
