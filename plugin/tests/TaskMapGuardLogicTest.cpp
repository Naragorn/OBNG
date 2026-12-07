// [Fix] TaskMapGuard (plugin/src/TaskMapGuardLogic.h): the mode from the INI, the hazard cell test, the decisions at a
// removal, a retirement and a replace, the waiting list, the summary line - and a model of the lock-free map's node
// protocol stepped through the bad interleavings, once in the game's order (the race shows: a reader's AddRef lands on
// a freed task or on the retired list's link) and once with the fix (it does not, and every task is released once).

#include "Check.h"
#include "TaskMapGuardLogic.h"

#include <cstring>
#include <string>

namespace tmg = obng::plugin::task_map_guard;

namespace {

// The map's nodes and tasks by index (1-based, 0 = none), two threads with three hazard cells each, each method one
// step of the game's functions (read 2026-12-07, 0x00432A00 .. 0x004348B0). Under kObserve the steps run the game's
// order; under kFixed they take the logic header's decisions, as the plugin's hooks do.
class Model {
public:
	static constexpr std::uint32_t kLink = 0x80000000u;  // a task field that holds the retired list's link

	explicit Model(tmg::Mode mode) : mode_(mode) {}

	std::uint32_t NewTask(int refs) {
		tasks_[++taskCount_].refs = refs;
		return taskCount_;
	}

	std::uint32_t NewNode(std::uint32_t task) {
		nodes_[++nodeCount_].data = task;
		return nodeCount_;
	}

	// A reader: its cell on the node (validated: the node was in the list), the load of the task field, the AddRef,
	// the release of its copy, the cells cleared at the end of the call.
	void Protect(int thread, std::uint32_t node) { cells_[3 * thread + 1] = node; }
	std::uint32_t Load(std::uint32_t node) const { return nodes_[node].data; }
	void AddRef(std::uint32_t value) { Touch(value, +1); }
	void Release(std::uint32_t value) { Touch(value, -1); }
	void Clear(int thread) { cells_[3 * thread] = cells_[3 * thread + 1] = cells_[3 * thread + 2] = 0; }

	// RemoveAt: the mark, the release right after it, the unlink, the retirement.
	void Mark(std::uint32_t node) { nodes_[node].marked = true; }
	void EagerRelease(std::uint32_t node) {
		if (tmg::EagerReleaseRuns(mode_) && nodes_[node].data != 0) {
			Release(nodes_[node].data);
			nodes_[node].data = 0;
		}
	}
	void Unlink(std::uint32_t node) { nodes_[node].linked = false; }
	void Retire(int thread, std::uint32_t node) {
		Drain(thread);
		if (tmg::AtRetire(mode_, Held(thread, node)) == tmg::Retire::kPark) {
			if (!parking_[thread].Add({node, 0})) {
				++kept_;
			}
			return;
		}
		GameDeleteNode(thread, node);
	}

	// SetAt's replace of a found node's task.
	void Replace(int thread, std::uint32_t node, std::uint32_t task) {
		Drain(thread);
		const tmg::Replace how = tmg::AtReplace(mode_, Held(thread, node));
		if (how == tmg::Replace::kGame) {  // the NiPointer assignment 0x004348B0: release the old, store, AddRef the new
			const std::uint32_t old = nodes_[node].data;
			if (old != task) {
				if (old != 0) {
					Release(old);
				}
				nodes_[node].data = task;
				AddRef(task);
			}
			return;
		}
		AddRef(task);
		const std::uint32_t old = nodes_[node].data;
		nodes_[node].data = task;
		if (old == 0) {
			return;
		}
		if (how == tmg::Replace::kExchangePark) {
			if (!parking_[thread].Add({node, old})) {
				++kept_;
			}
			return;
		}
		Release(old);
	}

	void Drain(int thread) {
		parking_[thread].Drain([&](std::uint32_t node) { return Held(thread, node); },
		                       [&](tmg::Parked entry) {
			                       if (entry.task != 0) {
				                       Release(entry.task);
			                       } else {
				                       GameDeleteNode(thread, entry.node);
			                       }
		                       });
	}

	int Errors() const { return errors_; }
	const std::string& FirstError() const { return firstError_; }
	bool Freed(std::uint32_t task) const { return tasks_[task].freed; }
	int Refs(std::uint32_t task) const { return tasks_[task].refs; }
	int Releases(std::uint32_t task) const { return tasks_[task].releasesAtZero; }
	std::uint32_t Waiting(int thread) const { return parking_[thread].Count(); }
	int Kept() const { return kept_; }

private:
	struct Task {
		int refs = 0;
		bool freed = false;
		int releasesAtZero = 0;
	};
	struct Node {
		std::uint32_t data = 0;
		bool marked = false;
		bool linked = true;
	};

	bool Held(int thread, std::uint32_t node) const {
		const std::uint32_t own[3] = {static_cast<std::uint32_t>(3 * thread), static_cast<std::uint32_t>(3 * thread + 1),
		                              static_cast<std::uint32_t>(3 * thread + 2)};
		return tmg::HeldByAnother(cells_, 6, own, node);
	}

	// DeleteNode 0x00432A00: release the task field, write the retired list's head into it.
	void GameDeleteNode(int thread, std::uint32_t node) {
		if (nodes_[node].data != 0) {
			Release(nodes_[node].data);
		}
		nodes_[node].data = kLink | retiredHead_[thread];
		retiredHead_[thread] = node;
	}

	void Touch(std::uint32_t value, int by) {
		if (value == 0) {
			return;
		}
		if ((value & kLink) != 0) {
			Error("a retired list's link taken for a task");
			return;
		}
		Task& task = tasks_[value];
		if (task.freed) {
			Error("a freed task touched");
			return;
		}
		task.refs += by;
		if (task.refs == 0) {
			task.freed = true;
			++task.releasesAtZero;
		}
	}

	void Error(const char* what) {
		if (errors_++ == 0) {
			firstError_ = what;
		}
	}

	tmg::Mode mode_;
	Task tasks_[8];
	Node nodes_[8];
	std::uint32_t taskCount_ = 0;
	std::uint32_t nodeCount_ = 0;
	std::uint32_t cells_[6] = {};
	std::uint32_t retiredHead_[2] = {};
	tmg::Parking<4> parking_[2];
	int errors_ = 0;
	int kept_ = 0;
	std::string firstError_;
};

constexpr int kReader = 0;
constexpr int kWriter = 1;

// The reader loads the task field, the remover runs RemoveAt to its end, the reader takes its AddRef.
void ReleaseBetweenLoadAndAddRef(tmg::Mode mode) {
	Model m(mode);
	const std::uint32_t task = m.NewTask(1);  // the map's reference only
	const std::uint32_t node = m.NewNode(task);
	m.Protect(kReader, node);
	const std::uint32_t copy = m.Load(node);
	m.Protect(kWriter, node);
	m.Mark(node);
	m.EagerRelease(node);
	m.Unlink(node);
	m.Retire(kWriter, node);
	m.Clear(kWriter);
	m.AddRef(copy);
	m.Clear(kReader);
	m.Release(copy);
	m.Drain(kWriter);
	if (mode == tmg::Mode::kObserve) {
		Check(m.Errors() > 0 && m.FirstError() == "a freed task touched", "game's order: the reader's AddRef lands on the freed task");
		return;
	}
	Check(m.Errors() == 0, "fixed: nothing touched after its release");
	Check(m.Freed(task) && m.Releases(task) == 1, "fixed: the task released once, after the reader's copy");
	Check(m.Waiting(kWriter) == 0, "fixed: nothing left waiting");
}

// The remover runs RemoveAt to its end before the reader loads the field: the field holds the retired list's link.
void LinkLoadedAsTask(tmg::Mode mode) {
	Model m(mode);
	const std::uint32_t task = m.NewTask(1);
	const std::uint32_t node = m.NewNode(task);
	m.Protect(kReader, node);
	m.Protect(kWriter, node);
	m.Mark(node);
	m.EagerRelease(node);
	m.Unlink(node);
	m.Retire(kWriter, node);
	m.Clear(kWriter);
	const std::uint32_t copy = m.Load(node);
	m.AddRef(copy);
	m.Clear(kReader);
	m.Release(copy);
	m.Drain(kWriter);
	if (mode == tmg::Mode::kObserve) {
		Check(m.Errors() > 0 && (copy & Model::kLink) != 0, "game's order: the reader takes the retired list's link for a task");
		return;
	}
	Check(m.Errors() == 0 && copy == task, "fixed: the reader loads the task, still held by its node");
	Check(m.Freed(task) && m.Releases(task) == 1, "fixed: released once, when the reader let go");
}

// A replace between the reader's load and its AddRef.
void ReplaceUnderReader(tmg::Mode mode) {
	Model m(mode);
	const std::uint32_t old = m.NewTask(1);    // the map's
	const std::uint32_t fresh = m.NewTask(1);  // the caller's own
	const std::uint32_t node = m.NewNode(old);
	m.Protect(kReader, node);
	const std::uint32_t copy = m.Load(node);
	m.Protect(kWriter, node);
	m.Replace(kWriter, node, fresh);
	m.Clear(kWriter);
	m.AddRef(copy);
	m.Clear(kReader);
	m.Release(copy);
	m.Drain(kWriter);
	if (mode == tmg::Mode::kObserve) {
		Check(m.Errors() > 0 && m.FirstError() == "a freed task touched", "game's order: the reader's AddRef lands on the replaced task, freed");
		return;
	}
	Check(m.Errors() == 0, "fixed: nothing touched after its release");
	Check(m.Freed(old) && m.Releases(old) == 1, "fixed: the old task released once, after the reader");
	Check(!m.Freed(fresh) && m.Refs(fresh) == 2 && m.Load(node) == fresh, "fixed: the new task held by the node and its caller");
}

// Another thread's Find unlinks and retires the node between the remover's mark and its release.
void HelperRetiresBeforeRemoverReleases(tmg::Mode mode) {
	Model m(mode);
	const std::uint32_t task = m.NewTask(1);
	const std::uint32_t node = m.NewNode(task);
	m.Protect(kWriter, node);  // RemoveAt's Find left its cell on the node
	m.Mark(node);
	m.Protect(kReader, node);  // the helper's Find stands on it, unlinks and retires it
	m.Unlink(node);
	m.Retire(kReader, node);
	m.Clear(kReader);
	m.EagerRelease(node);  // the remover goes on
	m.Clear(kWriter);
	m.Drain(kReader);
	if (mode == tmg::Mode::kObserve) {
		Check(m.Errors() > 0 && m.FirstError() == "a retired list's link taken for a task",
		      "game's order: the remover releases the link the helper wrote");
		return;
	}
	Check(m.Errors() == 0 && m.Freed(task) && m.Releases(task) == 1, "fixed: the helper's retirement waits for the remover, the task released once");
}

// No other thread on the node: the fix releases at the retirement, in the same call as the game.
void NoReader(tmg::Mode mode) {
	Model m(mode);
	const std::uint32_t task = m.NewTask(1);
	const std::uint32_t node = m.NewNode(task);
	m.Protect(kWriter, node);
	m.Mark(node);
	m.EagerRelease(node);
	m.Unlink(node);
	m.Retire(kWriter, node);
	const bool freedInCall = m.Freed(task);
	m.Clear(kWriter);
	Check(m.Errors() == 0 && freedInCall && m.Releases(task) == 1 && m.Waiting(kWriter) == 0,
	      mode == tmg::Mode::kObserve ? "game's order alone: released in RemoveAt" : "fixed alone: released in RemoveAt too, nothing waits");
}


void ModeAndCells() {
	Section("The mode from the INI");
	Check(tmg::ModeFromIni(0) == tmg::Mode::kOff && tmg::ModeFromIni(1) == tmg::Mode::kObserve && tmg::ModeFromIni(2) == tmg::Mode::kFixed, "0 .. 2");
	Check(tmg::ModeFromIni(3) == tmg::Mode::kOff && tmg::ModeFromIni(-1) == tmg::Mode::kOff, "anything else is off");
	Check(std::string(tmg::ModeName(tmg::Mode::kOff)) == "off" && std::string(tmg::ModeName(tmg::Mode::kObserve)) == "observe" &&
	          std::string(tmg::ModeName(tmg::Mode::kFixed)) == "fixed",
	      "the names");

	Section("Another thread's hazard cell on the node");
	{
		std::uint32_t cells[9] = {0, 0x100, 0, 0x200, 0x300, 0, 0, 0, 0x400};
		const std::uint32_t own[3] = {3, 4, 5};
		Check(tmg::HeldByAnother(cells, 9, own, 0x100), "a cell of thread 0 holds it");
		Check(tmg::HeldByAnother(cells, 9, own, 0x400), "a cell of thread 2 holds it");
		Check(!tmg::HeldByAnother(cells, 9, own, 0x200) && !tmg::HeldByAnother(cells, 9, own, 0x300), "the caller's own cells do not count");
		Check(!tmg::HeldByAnother(cells, 9, own, 0x500), "a node in no cell");
		Check(!tmg::HeldByAnother(cells, 9, own, 0), "a null node: never held (the empty cells are 0)");
		Check(!tmg::HeldByAnother(cells, 8, own, 0x400), "only the map's count of cells is read");
		const std::uint32_t outside[3] = {tmg::kNotOwn, tmg::kNotOwn, tmg::kNotOwn};
		Check(tmg::HeldByAnother(cells, 9, outside, 0x200), "own cells outside the array: every cell counts");
	}
}

void Decisions() {
	Section("The decisions");
	Check(tmg::AtRetire(tmg::Mode::kOff, true) == tmg::Retire::kGame && tmg::AtRetire(tmg::Mode::kObserve, true) == tmg::Retire::kGame,
	      "off and observe: the game's DeleteNode, reader or not");
	Check(tmg::AtRetire(tmg::Mode::kFixed, false) == tmg::Retire::kGame, "fixed, no reader: the game's DeleteNode");
	Check(tmg::AtRetire(tmg::Mode::kFixed, true) == tmg::Retire::kPark, "fixed, a reader: the node waits");
	Check(tmg::EagerReleaseRuns(tmg::Mode::kOff) && tmg::EagerReleaseRuns(tmg::Mode::kObserve), "off and observe: RemoveAt releases at the mark");
	Check(!tmg::EagerReleaseRuns(tmg::Mode::kFixed), "fixed: the release is left to the retirement");
	Check(tmg::AtReplace(tmg::Mode::kOff, true) == tmg::Replace::kGame && tmg::AtReplace(tmg::Mode::kObserve, true) == tmg::Replace::kGame,
	      "off and observe: the game's assignment");
	Check(tmg::AtReplace(tmg::Mode::kFixed, false) == tmg::Replace::kExchangeNow, "fixed, no reader: exchange, the old released now");
	Check(tmg::AtReplace(tmg::Mode::kFixed, true) == tmg::Replace::kExchangePark, "fixed, a reader: exchange, the old waits");
}

void WaitingList() {
	Section("The waiting list");
	{
		tmg::Parking<3> p;
		Check(p.Add({1, 0}) && p.Add({2, 7}) && p.Add({3, 0}), "three entries fit");
		Check(!p.Add({4, 0}) && p.Count() == 3, "a fourth does not: the caller keeps it");
		std::uint32_t seen[3] = {};
		std::uint32_t n = 0;
		const std::uint32_t gone = p.Drain([](std::uint32_t node) { return node == 2; }, [&](tmg::Parked e) { seen[n++] = e.node; });
		Check(gone == 2 && n == 2 && seen[0] == 1 && seen[1] == 3, "the free ones go, in their order");
		Check(p.Count() == 1, "the held one stays");
		std::uint32_t task = 0;
		Check(p.Drain([](std::uint32_t) { return false; }, [&](tmg::Parked e) { task = e.task; }) == 1 && task == 7 && p.Count() == 0,
		      "and goes once free, with its task");
		Check(p.Drain([](std::uint32_t) { return false; }, [](tmg::Parked) {}) == 0, "an empty list drains nothing");
	}
	{
		// A released task's destructor comes back: a nested retirement adds an entry and drains the list again.
		tmg::Parking<4> p;
		p.Add({1, 0});
		p.Add({2, 0});
		p.Add({3, 0});
		int nested = 0;
		std::uint32_t order[8] = {};
		std::uint32_t n = 0;
		const auto held = [](std::uint32_t node) { return node == 2 || node == 9; };
		const std::uint32_t gone = p.Drain(held, [&](tmg::Parked e) {
			order[n++] = e.node;
			if (e.node == 1 && nested++ == 0) {
				Check(p.Add({9, 0}), "the nested retirement parks a held node");
				Check(p.Drain(held, [&](tmg::Parked inner) { order[n++] = inner.node; }) == 0, "the nested pass finds nothing free");
			}
		});
		Check(gone == 2 && n == 2 && order[0] == 1 && order[1] == 3, "the outer pass releases 1 and 3 once each");
		Check(p.Count() == 2 && p.TakeLost() == 0, "the held 2 and the nested 9 wait, nothing lost");
	}
	{
		tmg::Parking<2> p;
		p.Add({1, 0});
		p.Add({2, 0});
		p.Drain([](std::uint32_t) { return true; }, [](tmg::Parked) {});
		Check(p.Count() == 2 && p.TakeLost() == 0, "all held: all back in their places");
		std::uint32_t lost = 0;
		p.Drain([](std::uint32_t node) { return node == 2; }, [&](tmg::Parked) {
			p.Add({7, 0});
			p.Add({8, 0});
		});
		lost = p.TakeLost();
		Check(lost == 1 && p.Count() == 2, "a nested pass that fills the list: the held entry that finds no room is counted lost");
	}
}

void ProtocolRaces() {
	Section("The protocol: a release between the reader's load and its AddRef");
	ReleaseBetweenLoadAndAddRef(tmg::Mode::kObserve);
	ReleaseBetweenLoadAndAddRef(tmg::Mode::kFixed);

	Section("The protocol: the retired list's link in the task field");
	LinkLoadedAsTask(tmg::Mode::kObserve);
	LinkLoadedAsTask(tmg::Mode::kFixed);

	Section("The protocol: a replace under a reader");
	ReplaceUnderReader(tmg::Mode::kObserve);
	ReplaceUnderReader(tmg::Mode::kFixed);

	Section("The protocol: a helper retires the node between the remover's mark and its release");
	HelperRetiresBeforeRemoverReleases(tmg::Mode::kObserve);
	HelperRetiresBeforeRemoverReleases(tmg::Mode::kFixed);

	Section("The protocol: no reader - the release in the same call as the game's");
	NoReader(tmg::Mode::kObserve);
	NoReader(tmg::Mode::kFixed);
}

void ProtocolWaiting() {
	Section("The protocol: a node held across a second retirement waits, then goes");
	{
		Model m(tmg::Mode::kFixed);
		const std::uint32_t a = m.NewTask(1);
		const std::uint32_t b = m.NewTask(1);
		const std::uint32_t na = m.NewNode(a);
		const std::uint32_t nb = m.NewNode(b);
		m.Protect(kReader, na);
		m.Mark(na);
		m.EagerRelease(na);
		m.Unlink(na);
		m.Retire(kWriter, na);
		Check(m.Waiting(kWriter) == 1 && !m.Freed(a), "the held node waits with its task");
		m.Mark(nb);
		m.EagerRelease(nb);
		m.Unlink(nb);
		m.Retire(kWriter, nb);
		Check(m.Waiting(kWriter) == 1 && !m.Freed(a) && m.Freed(b), "a second retirement: the free one goes, the held one still waits");
		m.Clear(kReader);
		m.Drain(kWriter);
		Check(m.Waiting(kWriter) == 0 && m.Freed(a) && m.Errors() == 0, "the reader gone: it goes too");
	}

	Section("The protocol: a full waiting list keeps the node for good");
	{
		Model m(tmg::Mode::kFixed);
		std::uint32_t tasks[5] = {};
		for (std::uint32_t i = 0; i < 5; ++i) {
			tasks[i] = m.NewTask(1);
			const std::uint32_t node = m.NewNode(tasks[i]);
			m.Protect(kReader, node);  // the reader moves along: each node is held when retired
			m.Mark(node);
			m.Unlink(node);
			m.Retire(kWriter, node);
		}
		// The reader's cell holds only the last node, so each retirement drained the ones before: nothing kept.
		Check(m.Kept() == 0 && m.Waiting(kWriter) == 1 && m.Freed(tasks[0]) && !m.Freed(tasks[4]), "a moving reader: one waits at a time");
	}
	{
		tmg::Parking<1> p;
		Check(p.Add({1, 0}) && !p.Add({2, 0}), "a list of one takes one");
	}
}

void PatchBytes() {
	Section("The patches' bytes");
	{
		// The inlined DeleteNode in Find 0x00432A60: after `mov edi,[esi+14h]; and edi,-2` at 0x00432B95 the node is in
		// EDI; push it, ECX = the interface, call DeleteNode 0x00432A00, jump to 0x00432BE4 where the block ends.
		std::uint8_t redirect[tmg::kRedirectLength] = {};
		Check(tmg::BuildRedirectPatch(redirect, 0x00432B9B, 0x00432A00, 0x00432BE4), "the redirect fits");
		const std::uint8_t expectRedirect[] = {0x57, 0x8B, 0xCE, 0xE8, 0x5D, 0xFE, 0xFF, 0xFF, 0xEB, 0x3F};
		Check(std::memcmp(redirect, expectRedirect, sizeof(expectRedirect)) == 0, "push edi; mov ecx,esi; call 0x00432A00; jmp short 0x00432BE4");
		Check(!tmg::BuildRedirectPatch(redirect, 0x00432B9B, 0x00432A00, 0x00432B9B + 10 + 0x80), "an end out of a short jump's reach: refused");
		Check(!tmg::BuildRedirectPatch(redirect, 0x00432B9B, 0x00432A00, 0x00432B9B), "an end before the patch's own end: refused");

		// RemoveAt's release at 0x004333FC (EDI = the task field, ESI = the interface) up to 0x00433424.
		std::uint8_t eager[tmg::kEagerLength] = {};
		Check(tmg::BuildEagerPatch(eager, 0x004333FC, 0x10001000, 0x00433424), "the release's patch fits");
		const std::uint32_t eagerRel = 0x10001000u - (0x004333FCu + 7);
		const std::uint8_t expectEager[] = {0x57, 0x56, 0xE8, static_cast<std::uint8_t>(eagerRel), static_cast<std::uint8_t>(eagerRel >> 8),
		                                    static_cast<std::uint8_t>(eagerRel >> 16), static_cast<std::uint8_t>(eagerRel >> 24), 0xEB, 0x1F};
		Check(std::memcmp(eager, expectEager, sizeof(expectEager)) == 0, "push edi; push esi; call hook; jmp short 0x00433424");

		// SetAt's replace at 0x00433323: the source already pushed; push the interface, call, nops to the next jump.
		std::uint8_t replace[tmg::kReplaceLength] = {};
		Check(tmg::BuildReplacePatch(replace, 0x00433323, 0x10002000), "the replace's patch fits");
		const std::uint32_t replaceRel = 0x10002000u - (0x00433323u + 6);
		const std::uint8_t expectReplace[] = {0x56, 0xE8, static_cast<std::uint8_t>(replaceRel), static_cast<std::uint8_t>(replaceRel >> 8),
		                                      static_cast<std::uint8_t>(replaceRel >> 16), static_cast<std::uint8_t>(replaceRel >> 24),
		                                      0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
		Check(std::memcmp(replace, expectReplace, sizeof(expectReplace)) == 0, "push esi; call hook; eight nops");
	}
}

void SummaryLine() {
	Section("The summary line");
	{
		tmg::Counts now;
		now.removals = 10;
		now.removalsRead = 2;
		now.retirements = 12;
		now.retirementsRead = 3;
		now.replaces = 4;
		now.replacesRead = 1;
		now.parked = 4;
		now.released = 3;
		now.kept = 0;
		tmg::Counts last;
		last.removals = 4;
		last.retirements = 5;
		const tmg::Counts w = tmg::Window(now, last);
		Check(w.removals == 6 && w.retirements == 7 && w.removalsRead == 2 && w.parked == 4, "a window is now minus the last");
		char line[400];
		tmg::FormatSummary("the IO task queue", w, tmg::Mode::kObserve, line, sizeof(line));
		Check(std::string(line) ==
		          "Fix: task map guard (observe), the IO task queue - 6 removals, 2 with a reader on the node; 7 retirements, 3 with a reader; 4 "
		          "replaces, 1 with a reader",
		      "observe: the counts");
		tmg::FormatSummary("the 32-bit-key maps", w, tmg::Mode::kFixed, line, sizeof(line));
		Check(std::strstr(line, "(fixed), the 32-bit-key maps") != nullptr && std::strstr(line, "; 4 waited for a reader, 3 released since, 0 kept") != nullptr,
		      "fixed: and the waiting");
		char tiny[16];
		const int n = tmg::FormatSummary("x", w, tmg::Mode::kFixed, tiny, sizeof(tiny));
		Check(n > 0 && std::strlen(tiny) == sizeof(tiny) - 1, "a short buffer: cut, still a string");
	}
}

}  // namespace

int main() {
	ModeAndCells();
	Decisions();
	WaitingList();
	ProtocolRaces();
	ProtocolWaiting();
	PatchBytes();
	SummaryLine();
	return Failures();
}
