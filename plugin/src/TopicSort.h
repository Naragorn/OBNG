#pragma once
// [Route] TopicSort=0|1|2|3 (TopicSortLogic.h has the reading): TESTopic::SortTopics 0x0052F6D0, the bubble sort over
// the topic list, as a stable merge sort over the game's own comparison. 0 the game's own (nothing patched), 1 the
// game's sort counted and timed, 2 the merge sort, 3 both (the game's order kept, the two compared). One entry detour.

#include "ShadowTimeInfo.h"

namespace obng::plugin {

void InstallTopicSort(const char* iniPath, LogFn log);
void LogTopicSortSummary();

}  // namespace obng::plugin
