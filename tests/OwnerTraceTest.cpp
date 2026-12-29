#include "Check.h"
#include "../tools/bench/frames/OwnerTrace.h"

#include <thread>

using namespace obng::bench::owners;
namespace {
void Order() {
    Trace<3> log;
    auto first = log.Reserve();
    auto second = log.Reserve();
    unsigned n{};
    auto collect = [&](Id i, Event e) {
        ++n;
        Check(i == n && e.tick == i + 2 && e.caller == i + 10 && e.delta == -1, "ordered publication");
    };
    log.Publish(second, {4, 12, 12, -1, 0});
    Check(!log.Drain(collect), "no hole");
    log.Publish(first, {3, 11, 12, -1, 1});
    Check(log.Drain(collect) == 2 && n == 2, "resume from publication barrier");
    log.Publish(log.Reserve(), {5, 13, 12, -1, 0});
    Check(!log.Reserve() && log.Total() == 4, "count overflow");
    log.Publish(0, {});
    log.Publish(4, {});
    Check(log.Drain(collect) == 3 && log.Drain(collect) == 3 && n == 3, "no wrap or replay");
}

void Writers() {
    Trace<2000> log;
    auto writer = [&](Id id) {
        for (Id i = 0; i < 1000; ++i) log.Publish(log.Reserve(), {i, id, id + 10, 1, 0});
    };
    std::thread a(writer, 1), b(writer, 2);
    unsigned next[2]{};
    bool ok = true;
    auto read = [&](Id, Event e) {
        if ((e.caller != 1 && e.caller != 2) || e.thread != e.caller + 10 || e.tick != next[e.caller - 1]++)
            ok = false;
    };
    log.Drain(read);
    a.join();
    b.join();
    Check(log.Drain(read) == 2000 && ok && next[0] == 1000 && next[1] == 1000, "concurrent producers");
}
}  // namespace

int main() {
    Section("References to one model generation");
    Target focus;
    Check(!focus.Matches(0) && !focus.Start(0) && !focus.Start(Target::closed), "sentinels");
    Check(focus.Start(100) && !focus.Start(200) && !focus.Matches(200), "first model only");
    focus.Retire(200);
    Check(focus.Matches(100), "unrelated free");
    focus.Retire(100);
    Check(!focus.Matches(100) && !focus.Start(100) && !focus.Start(300) &&
          !focus.Matches(Target::closed), "never follow address reuse");
    Order();
    Writers();
    return Failures();
}
