#include "Check.h"
#include "../tools/bench/frames/ArenaLogic.h"

namespace {
using namespace obng::bench::arena;
struct Port {
    Id count{50}, cell{1}, calls{}, duplicate{}, missing{}, vanish{};
    bool loop{}, locked{}, moved{};
    Id Arena() const { return (moved && calls) ? 0 : cell; }
    void Lock(Id c) { Check(c == 1 && !locked, "enter lock"); locked = true; }
    void Unlock(Id c) { Check(c == 1 && locked, "unlock"); locked = false; }
    Id Head(Id) const { return count + 1; }
    Id Next(Id n) const { return loop && n == 1 ? 1 : n - 1; }
    Id Entry(Id n) const {
        Check(locked, "list read under lock");
        return n == 1 ? 0 : n == duplicate ? 1 : n - 1;
    }
    Id Bandit(Id ref, Id c) const { return c == 1 ? ref : 0; }
    Id Lookup(Id id) const {
        Check(!locked && id && id <= count, "valid id outside lock");
        return id == missing || (calls && vanish == id) ? 0 : id;
    }
    bool Command(Id ref) {
        Check(!locked && ref == calls + 1, "unique ordered commands outside lock");
        return (++calls % 2) != 0;
    }
};
void Trial(Port p, Status expected, Id commands = 0) {
    const auto r = Start(p);
    Check(!p.locked && p.calls == commands && r.sent == commands, "balanced lock, expected command count");
    Check(r.acknowledged == (commands + 1) / 2 && r.status == expected, "separate status and acknowledgements");
}
}  // namespace

int main() {
    Section("Arena stimulus");
    Trigger t{};
    Check(!t.Due(0, 60) && !t.Due(1, 0xFFFFFE00u), "first target arms");
    Check(!t.Due(4, 1487) && t.Due(4, 1488) && !t.Due(39, 7000), "one event across timer wrap");
    Trigger cancelled{};
    Check(!cancelled.Due(2, 0) && !cancelled.Due(0, 2000) && !cancelled.Due(2, 2500), "combat ended");
    Trial({}, Status::Sent, 50);
    Trial({.cell = 0}, Status::Outside);
    Trial({.count = 0}, Status::Incomplete);
    Trial({.count = 49}, Status::Incomplete);
    Trial({.count = 51}, Status::TooMany);
    Trial({.duplicate = 23}, Status::Duplicate);
    Trial({.loop = true}, Status::Invalid);
    Trial({.missing = 47}, Status::Changed);
    Trial({.vanish = 43}, Status::Changed, 42);
    Trial({.moved = true}, Status::Changed, 1);
    Port crowded{.count = 64};
    Check(Start<64>(crowded).sent == 64 && crowded.calls == 64 && !crowded.locked, "larger arena");
    Port small;
    Check(Start<64>(small).status == Status::Incomplete && !small.calls && !small.locked, "expected 64");
    Trial({.count = 64}, Status::TooMany);
    return Failures();
}
