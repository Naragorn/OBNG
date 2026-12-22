#pragma once

// Whether a newer OBNG has been released, and when to say so - over plain values. The request is UpdateFetch.cpp's,
// the message box UpdateNotice.cpp's. The rules for a tag are those of OBVR's core/UpdateNotice.h (the same author):
// one that cannot be read never counts as newer.

#include <array>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

#include "Types.h"

namespace obng::plugin::update_notice {

using Version = std::array<UInt32, 3>;

// "v0.1.5" or "0.1.5" (plugin/VERSION's shape, x.y.z); anything else is no version.
inline std::optional<Version> ParseVersion(std::string_view text) {
	if (!text.empty() && (text.front() == 'v' || text.front() == 'V')) {
		text.remove_prefix(1);
	}
	Version version{};
	std::size_t part = 0;
	std::size_t digits = 0;
	for (const char c : text) {
		if (c >= '0' && c <= '9' && digits < 6) {
			version[part] = version[part] * 10u + static_cast<UInt32>(c - '0');
			++digits;
		} else if (c == '.' && digits != 0 && part + 1 < version.size()) {
			++part;
			digits = 0;
		} else {
			return std::nullopt;
		}
	}
	return part + 1 == version.size() && digits != 0 ? std::optional<Version>(version) : std::nullopt;
}

inline std::string Text(const Version& v) {
	char text[40];
	std::snprintf(text, sizeof(text), "%u.%u.%u", v[0], v[1], v[2]);
	return text;
}

// The value of "tag_name" in GitHub's release answer; empty when it is missing, cut off or not a plain string.
// The key's first place counts: it stands before the release text, which could quote it only with escapes.
inline std::string_view TagName(std::string_view json) {
	constexpr std::string_view kKey = "\"tag_name\"";
	constexpr std::string_view kSpace = " \t\r\n";
	std::size_t at = json.find(kKey);
	if (at == std::string_view::npos) {
		return {};
	}
	at = json.find_first_not_of(kSpace, at + kKey.size());
	if (at == std::string_view::npos || json[at] != ':') {
		return {};
	}
	at = json.find_first_not_of(kSpace, at + 1);
	if (at == std::string_view::npos || json[at] != '"') {
		return {};
	}
	const std::size_t end = json.find_first_of("\"\\", ++at);
	return end == std::string_view::npos || json[end] == '\\' ? std::string_view{} : json.substr(at, end - at);
}

enum class Verdict { Unreadable, UpToDate, Skipped, Newer };

// `skipped`: the version the player chose not to hear about again; a later one is said again.
inline Verdict Judge(std::string_view latest, std::string_view running, std::string_view skipped) {
	const auto a = ParseVersion(latest);
	const auto b = ParseVersion(running);
	if (!a || !b) {
		return Verdict::Unreadable;
	}
	if (*a <= *b) {
		return Verdict::UpToDate;
	}
	const auto s = ParseVersion(skipped);
	return s && *a <= *s ? Verdict::Skipped : Verdict::Newer;
}

// The box's text; both are versions already (Judge).
inline std::string BoxText(const Version& latest, const Version& running) {
	return "OBNG " + Text(latest) + " is out. You have " + Text(running) + ".\n\nYou can download it from Nexus Mods or GitHub.";
}

constexpr const char* kButtonOk = "OK";
constexpr const char* kButtonSkip = "Skip this version";
constexpr int kSkipIndex = 1;  // the buttons count from 0 in the order they are given

// The box opens once a session, over the main menu alone, after the menu has been on top for a moment: another
// window there (OBVR's own notices, the load menu, a question) has its turn first, and the game is never covered.
constexpr UInt32 kMenuIdMain = 0x414;
constexpr UInt32 kSettleSteps = 60;

class Opening {
public:
	// Called at every step while there is something to say; true at the one step where the box opens.
	bool Step(UInt32 topMenu) {
		if (opened_) {
			return false;
		}
		settled_ = topMenu == kMenuIdMain ? settled_ + 1 : 0;
		opened_ = settled_ >= kSettleSteps;
		return opened_;
	}

private:
	UInt32 settled_ = 0;
	bool opened_ = false;
};

// Without the key in the INI the check is on (an INI from before it), but not in a harness run: OBNG-test.ini stands
// for those, and a box over the main menu would hold the run up.
inline bool OnByDefault(std::string_view iniPath) {
	constexpr std::string_view kTestIni = "OBNG-test.ini";
	return iniPath.size() < kTestIni.size() || iniPath.substr(iniPath.size() - kTestIni.size()) != kTestIni;
}

}  // namespace obng::plugin::update_notice
