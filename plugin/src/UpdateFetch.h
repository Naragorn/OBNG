#pragma once

// Asks GitHub which OBNG release is the latest (GET api.github.com/repos/Naragorn/OBNG/releases/latest; drafts and
// prereleases are never in that answer) and for the news (GET raw.githubusercontent.com/Naragorn/OBNG/main/news.txt).
// Nothing is sent but the requests: no settings, no identifiers.

#include <string>

namespace obng::plugin {

struct LatestRelease {
	std::string tag;      // "v0.1.5"; empty when there was no usable answer
	std::string problem;  // then: why, for the log
};

struct NewsFile {
	std::string text;     // as it is on GitHub (NewsLogic.h reads it); empty when there is none
	std::string problem;  // why there was no answer, for the log; empty when there simply is no file
};

// Both block for as long as the request takes: for a thread of its own.
LatestRelease FetchLatestRelease();
NewsFile FetchNews();

}  // namespace obng::plugin
