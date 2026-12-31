#pragma once

// The news a player is told once in the main menu: news.txt at the top of the repository's branch main, written by hand
// (docs/news.md). Over plain values; the request is UpdateFetch.cpp's, the message box UpdateNotice.cpp's.
//
//   OBNG news 3
//   OBNG for Viblivion is out!
//
//   You can find it on Nexus Mods or GitHub.
//
// The first line keeps anything else a server could answer out of the game; its number is what a player has seen.

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "Types.h"

namespace obng::plugin::news {

struct News {
	UInt32 number = 0;  // from 1
	std::string text;
};

constexpr std::string_view kSpace = " \t\r\n";
constexpr std::string_view kHead = "OBNG news ";
constexpr std::string_view kByteOrderMark = "\xEF\xBB\xBF";
constexpr std::size_t kMostText = 600;  // the box grows with its text; one this long still fits the screen

// Reads a number and takes it off the front; nothing for none or one that is too long.
inline std::optional<UInt32> TakeNumber(std::string_view& text) {
	UInt32 number = 0;
	std::size_t digits = 0;
	while (digits < text.size() && text[digits] >= '0' && text[digits] <= '9') {
		if (digits == 9) {
			return std::nullopt;
		}
		number = number * 10u + static_cast<UInt32>(text[digits++] - '0');
	}
	text.remove_prefix(digits);
	return digits != 0 ? std::optional<UInt32>(number) : std::nullopt;
}

inline std::string_view Trimmed(std::string_view text) {
	const std::size_t first = text.find_first_not_of(kSpace);
	return first == std::string_view::npos ? std::string_view{} : text.substr(first, text.find_last_not_of(kSpace) - first + 1);
}

// The game's fonts know no UTF-8: a character outside ASCII becomes one question mark.
inline std::string Plain(std::string_view text) {
	std::string plain;
	for (const char c : text) {
		const auto byte = static_cast<unsigned char>(c);
		if (byte >= 0xC0) {
			plain += '?';
		} else if (byte == '\t') {
			plain += ' ';
		} else if (byte == '\n' || (byte >= 0x20 && byte < 0x7F)) {
			plain += c;
		}
	}
	return plain;
}

inline bool IsBlank(std::string_view file) {
	return Trimmed(file.substr(0, kByteOrderMark.size()) == kByteOrderMark ? file.substr(kByteOrderMark.size()) : file).empty();
}

inline std::optional<News> Parse(std::string_view file) {
	if (file.substr(0, kByteOrderMark.size()) == kByteOrderMark) {
		file.remove_prefix(kByteOrderMark.size());
	}
	if (file.substr(0, kHead.size()) != kHead) {
		return std::nullopt;
	}
	file.remove_prefix(kHead.size());
	const auto number = TakeNumber(file);
	const std::size_t end = file.find('\n');
	if (number.value_or(0) == 0 || end == std::string_view::npos || !Trimmed(file.substr(0, end)).empty()) {
		return std::nullopt;
	}
	std::string text = Plain(Trimmed(file.substr(end)));
	if (text.empty()) {
		return std::nullopt;
	}
	if (text.size() > kMostText) {
		text = std::string(Trimmed(std::string_view(text).substr(0, kMostText - 3))) + "...";
	}
	return News{*number, text};
}

// What OBNG-news-seen.txt keeps: the last news the player closed, and one that an update notice went ahead of.
struct Seen {
	UInt32 closed = 0;
	UInt32 waiting = 0;
};

inline Seen ParseSeen(std::string_view line) {
	Seen seen;
	seen.closed = TakeNumber(line).value_or(0);
	line = Trimmed(line);
	seen.waiting = TakeNumber(line).value_or(0);
	return seen;
}

inline std::string Text(const Seen& seen) { return std::to_string(seen.closed) + " " + std::to_string(seen.waiting); }

enum class Box { None, Update, News };

// One box a start. The update goes first, but only once ahead of the same news: a player who stays on an old version
// is told of the update at every start and would never get to the news.
inline Box Choose(bool update, UInt32 news, const Seen& seen) {
	const bool fresh = news > seen.closed;
	if (update && !(fresh && seen.waiting == news)) {
		return Box::Update;
	}
	return fresh ? Box::News : Box::None;
}

}  // namespace obng::plugin::news
