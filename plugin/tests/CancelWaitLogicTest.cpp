// [Probe] CancelWaits (plugin/src/CancelWaitLogic.h): the key, which cancel a sleep belongs to when cancels nest, the
// table of waits by task type, the order of the summary's rows, the type names from RTTI and the summary line.

#include "Check.h"
#include "CancelWaitLogic.h"

#include <cstring>
#include <string>

namespace cw = obng::plugin::cancel_wait;

namespace {

void KeyAndFrames() {
	Section("The key");
	Check(!cw::Enabled(0) && cw::Enabled(1) && !cw::Enabled(2) && !cw::Enabled(-1), "1 on, anything else off");

	Section("A sleep belongs to the innermost cancel");
	{
		cw::Stack stack;
		cw::Slept(stack, 50);  // a sleep outside any cancel: nobody's
		cw::Frame outer;
		cw::Enter(stack, outer, 0xA36D00);  // CancelTask(QueuedReference)
		cw::Frame inner;
		cw::Enter(stack, inner, 0xA36CE4);  // its QueuedFile::Cancel -> CancelTask(child QueuedHead)
		cw::Slept(stack, 100);
		cw::Slept(stack, 120);
		cw::Leave(stack, inner);
		cw::Slept(stack, 7);  // the reference itself was running
		cw::Leave(stack, outer);
		Check(inner.type == 0xA36CE4 && inner.wait.sleeps == 2 && inner.wait.ticks == 220, "the child's two sleeps are the child's");
		Check(outer.type == 0xA36D00 && outer.wait.sleeps == 1 && outer.wait.ticks == 7, "the parent's own sleep is the parent's");
		Check(stack.top == nullptr, "the stack empty again");
	}
}

void TableAndRanks() {
	Section("The table by type");
	{
		cw::Table<3> t;
		t.Record(0xA36CE4, {2, 300});
		t.Record(0xA36B6C, {1, 150});
		t.Record(0xA36CE4, {1, 500});
		Check(t.Count() == 2, "two types");
		const cw::Row& head = t.Rows()[0];
		Check(head.type == 0xA36CE4 && head.cancels == 2 && head.sleeps == 3 && head.ticks == 800 && head.longest == 500, "a type's cancels, sleeps, time, longest");
		t.Record(0xA00001, {1, 10});
		t.Record(0xA00002, {1, 20});  // the table is full: into the last row, "other"
		t.Record(0xA00003, {1, 30});
		Check(t.Count() == 3 && t.Rows()[2].type == 0 && t.Rows()[2].cancels == 3 && t.Rows()[2].ticks == 60 && t.Rows()[2].longest == 30,
		      "full: the third row turns into the others");
		const cw::Row total = t.Total();
		Check(total.cancels == 6 && total.sleeps == 7 && total.ticks == 1010 && total.longest == 500, "the total over the rows");
		t.Record(0, {0, 0});
		Check(t.Total().cancels == 6, "a cancel that did not wait is not recorded");
		t.Clear();
		Check(t.Count() == 0 && t.Total().cancels == 0, "cleared for the next window");
	}

	Section("The rows by time");
	{
		cw::Row rows[4];
		rows[0].ticks = 10;
		rows[1].ticks = 40;
		rows[2].ticks = 40;
		rows[3].ticks = 5;
		std::uint32_t order[4] = {};
		Check(cw::Ranked(rows, 4, order, 3) == 3 && order[0] == 1 && order[1] == 2 && order[2] == 0, "longest first, ties in table order, three at most");
		Check(cw::Ranked(rows, 0, order, 3) == 0, "no rows");
	}
}

void NamesAndSummary() {
	Section("The type's name from RTTI");
	{
		char name[32];
		cw::TypeName(".?AVQueuedHead@@", name, sizeof(name));
		Check(std::string(name) == "QueuedHead", "a class: the decoration taken off");
		cw::TypeName(".?AUSomeStruct@@", name, sizeof(name));
		Check(std::string(name) == "SomeStruct", "a struct too");
		cw::TypeName("Plain", name, sizeof(name));
		Check(std::string(name) == "Plain", "no decoration: as it is");
		cw::TypeName(nullptr, name, sizeof(name));
		Check(std::string(name) == "?", "none: a question mark");
		char tiny[5];
		cw::TypeName(".?AVQueuedHead@@", tiny, sizeof(tiny));
		Check(std::string(tiny) == "Queu", "a short buffer: cut");
	}

	Section("The summary line");
	{
		char line[400];
		cw::Row none;
		cw::FormatSummary(nullptr, 0, nullptr, none, 1000.0, line, sizeof(line));
		Check(std::string(line) == "Probe: cancel waits - the main thread waited in no cancel; other threads in 0", "a quiet window");
		cw::Row rows[2];
		rows[0].type = 0xA36B6C;
		rows[0].cancels = 1;
		rows[0].sleeps = 1;
		rows[0].ticks = 15600;
		rows[0].longest = 15600;
		rows[1].type = 0xA36CE4;
		rows[1].cancels = 2;
		rows[1].sleeps = 4;
		rows[1].ticks = 62000;
		rows[1].longest = 46000;
		const char* names[2] = {"QueuedModel", "QueuedHead"};
		cw::Row others;
		others.cancels = 3;
		others.ticks = 2000;
		cw::FormatSummary(rows, 2, names, others, 1000.0, line, sizeof(line));
		Check(std::string(line) ==
		          "Probe: cancel waits - the main thread waited in 3 cancels (5 sleeps, 77.6 ms, the longest 46.0 ms): QueuedHead 2 / 62.0 ms, "
		          "QueuedModel 1 / 15.6 ms; other threads in 3 (2.0 ms)",
		      "the main thread's waits by type, longest first, and the other threads'");
		char tiny[24];
		const int n = cw::FormatSummary(rows, 2, names, others, 1000.0, tiny, sizeof(tiny));
		Check(n > 0 && std::strlen(tiny) == sizeof(tiny) - 1, "a short buffer: cut, still a string");
	}
}

}  // namespace

int main() {
	KeyAndFrames();
	TableAndRanks();
	NamesAndSummary();
	return Failures();
}
