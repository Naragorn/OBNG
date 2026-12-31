// What the news in the main menu decide (plugin/src/NewsLogic.h).

#include "Check.h"
#include "NewsLogic.h"

using namespace obng::plugin::news;

namespace {

bool Reads(std::string_view file, UInt32 number, std::string_view text) {
	const auto read = Parse(file);
	return read && read->number == number && read->text == text;
}

void Files() {
	Section("Parse: a head with a number, then the text");
	Check(Reads("OBNG news 3\nIt is out!\n\nOn Nexus Mods.\n", 3, "It is out!\n\nOn Nexus Mods."), "as docs/news.md has it");
	Check(Reads("\xEF\xBB\xBFOBNG news 12 \r\n\r\nIt is out!\r\n\r\nOn Nexus Mods.\r\n\r\n", 12, "It is out!\n\nOn Nexus Mods."), "written on Windows");
	Check(Reads("OBNG news 1\n100% of it, %s and\ttabs", 1, "100% of it, %s and tabs"), "a percent sign is a character");
	Check(Reads("OBNG news 1\nOBVR\xE2\x80\x99s \xC3\xBC\x01!", 1, "OBVR?s ?!"), "a character the game's fonts lack is one question mark");
	for (const char* bad : {"", "\n", "OBNG news", "OBNG news 3", "OBNG news 3\n", "OBNG news 3\n \r\n", "OBNG news 0\ntext", "OBNG news \ntext",
	                        "OBNG news -1\ntext", "OBNG news 3 text\ntext", "OBNG news 1234567890\ntext", "It is out!\n", "obng news 3\ntext",
	                        "<!DOCTYPE html>\n<html>", "404: Not Found"}) {
		Check(!Parse(bad), bad);
	}

	Section("Parse: a text that is too long is cut");
	const std::string head = "OBNG news 1\n";
	Check(Parse(head + std::string(kMostText, 'x'))->text == std::string(kMostText, 'x'), "the longest one stays");
	const std::string cut = Parse(head + std::string(kMostText + 1, 'x'))->text;
	Check(cut.size() == kMostText && cut.substr(kMostText - 4) == "x...", "one more is cut");

	Section("IsBlank: no news, which is no mistake");
	Check(IsBlank("") && IsBlank(" \r\n\n") && IsBlank("\xEF\xBB\xBF\r\n"), "an emptied file");
	Check(!IsBlank("x") && !IsBlank("\xEF\xBB\xBFOBNG news 1\n"), "anything else");
}

void SeenFile() {
	Section("OBNG-news-seen.txt");
	const auto is = [](std::string_view line, UInt32 closed, UInt32 waiting) {
		const Seen seen = ParseSeen(line);
		return seen.closed == closed && seen.waiting == waiting;
	};
	Check(is(Text({3, 0}), 3, 0) && is(Text({0, 4}), 0, 4) && is(Text({3, 4}), 3, 4), "read as written");
	Check(is("", 0, 0) && is("rubbish", 0, 0) && is("3", 3, 0), "no file, one that is none, one edited by hand");
}

// Starts with the same answers from GitHub, a click on OK each time: what comes up, as letters.
std::string Starts(bool update, UInt32 news, Seen seen, int count) {
	std::string boxes;
	for (int i = 0; i < count; ++i) {
		switch (Choose(update, news, seen)) {
			case Box::None:
				boxes += '-';
				break;
			case Box::Update:
				boxes += 'U';
				if (news > seen.closed) {
					seen.waiting = news;
				}
				break;
			case Box::News:
				boxes += 'N';
				seen = {news, 0};
				break;
		}
	}
	return boxes;
}

void Choices() {
	Section("Choose: one box a start, each news once");
	Check(Starts(false, 0, {}, 3) == "---", "nothing to say");
	Check(Starts(false, 1, {}, 3) == "N--", "news alone");
	Check(Starts(true, 0, {}, 3) == "UUU", "an update alone, at every start as before");
	Check(Starts(true, 1, {}, 4) == "UNUU", "both: the update, then the news, then the update again");
	Check(Starts(false, 3, {3, 0}, 2) == "--" && Starts(false, 2, {3, 0}, 2) == "--", "seen before, or older than the one seen");
	Check(Starts(false, 4, {3, 0}, 2) == "N-", "the next one");
	Check(Starts(true, 5, {3, 4}, 3) == "UNU", "a later one than the one that waited");
	Check(Starts(false, 4, {3, 4}, 2) == "N-", "updated while it waited");
}

}  // namespace

int main() {
	Files();
	SeenFile();
	Choices();
	return Failures();
}
