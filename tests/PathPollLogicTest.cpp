#include "Check.h"
#include <initializer_list>
#include "engine/world/PathPollLogic.h"

namespace {
namespace pp = obng::engine::path_poll;
using H = pp::Handle;

struct Port {
	H before = 1, after = 1;
	pp::State queues{0, 2, 5, 1, 6};
	bool complete = true;
	int high{}, tested{}, advances{}, reads{};
	H Manager() const { return high ? after : before; }
	void High(H process, H delta, H sleep) {
		Check(process == 20 && delta == 0x7FC01234 && sleep < 2, "high parameters unchanged");
		++high;
	}
	pp::State Queues(H handle) {
		Check(high == 1 && handle == before && before == after, "read the same manager after high");
		++reads;
		return queues;
	}
	bool Completed(H worker) {
		Check(worker == 6 && reads == 1, "checked only a live worker");
		++tested;
		return complete;
	}
	void Update(H handle) {
		Check(handle == before && tested == 1 && high == 1, "advance after a ready observation");
		++advances;
	}
};

void Turn(Port p, bool advance, pp::Result expected, int reads, int tests, H sleep = 0) {
	const auto result = pp::HighThenPoll(p, 20, 0x7FC01234, sleep, advance);
	Check(expected == result && p.high == 1 && p.reads == reads && p.tested == tests, "gate before touching worker");
	Check(p.advances == int(expected == pp::Result::Advanced), "at most one extra poll");
}
}  // namespace

int main() {
	Section("Low-priority path handoff");
	Turn({}, true, pp::Result::Advanced, 1, 1);
	Turn({}, false, pp::Result::Ready, 1, 1);
	Turn({}, true, pp::Result::Skipped, 0, 0, 1);
	Turn({0, 1}, true, pp::Result::Skipped, 0, 0);
	Turn({1, 0}, true, pp::Result::Skipped, 0, 0);
	Turn({1, 2}, true, pp::Result::Skipped, 0, 0);
	Port p;
	p.complete = false;
	Turn(p, true, pp::Result::Skipped, 1, 1);
	for (auto state : {pp::State{1, 2, 5, 1, 6}, pp::State{0, 1, 5, 1, 6}, pp::State{0, 0, 5, 1, 6},
	                   pp::State{0, 2, 0, 1, 6}, pp::State{0, 2, 5, 0, 6}, pp::State{0, 2, 5, 2, 6},
	                   pp::State{0, 2, 5, 3, 6}, pp::State{0, 2, 5, 1, 0}}) {
		p.queues = state;
		Turn(p, true, pp::Result::Skipped, 1, 0);
	}
	return Failures();
}
