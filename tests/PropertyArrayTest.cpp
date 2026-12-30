#include "Check.h"
#include <initializer_list>
#include "../src/engine/scene/PropertyArrayLogic.h"

namespace pa = obng::engine::scene::property_array;
using pa::Result;

namespace {
struct Fake {
    pa::Slots slots{};
    int reads{}, writes{}, calls{};
    bool changed{};
    pa::Slots Read() {
        ++reads;
        return slots;
    }
    void Write(const pa::Slots& s) {
        ++writes;
        slots = s;
    }
    void Original() {
        ++calls;
        slots = {};
        if (changed) slots.handles[9] = 7;
    }
};

void Initialize() {
    Fake p;
    for (auto& h : p.slots.handles) h = ~0u;
    Check(pa::Apply<true>(p, true, false) == Result::Routed && pa::Empty(p.slots), "zero every slot");
    Check(!p.calls && !p.reads && p.writes == 1, "no read of uninitialized storage");
    Check(pa::Apply<true>(p, true, true) == Result::Match && p.calls == 1, "compare through the original");
    p.changed = true;
    Check(pa::Apply<true>(p, true, true) == Result::Mismatch && p.calls == 2, "detect changed constructor");
    Check(p.slots.handles[9] == 7 && p.writes == 1, "keep native output");
}

void Release() {
    Fake p;
    Check(pa::Apply<false>(p, true, false) == Result::Routed && !p.calls && !p.writes, "skip only empty release");
    Check(pa::Apply<false>(p, true, true) == Result::Match && p.calls == 1, "confirm empty release");
    p.changed = true;
    Check(pa::Apply<false>(p, true, true) == Result::Mismatch && p.calls == 2, "detect changed destructor");
    for (bool compare : {false, true}) {
        for (unsigned i = 0; i < 10; ++i) {
            Fake q;
            q.slots.handles[i] = 0x80000000u;
            Check(pa::Apply<false>(q, true, compare) == Result::Original, "any remaining handle needs the game");
            Check(q.calls == 1 && q.reads == 1 && !q.writes, "single original release");
        }
    }
}

void Refuse() {
    Check(pa::Shape(4, 10) && !pa::Shape(8, 10) && !pa::Shape(4, 9) && !pa::Shape(4, 11), "fixed shape only");
    for (bool compare : {false, true}) {
        Fake p;
        Check(pa::Apply<true>(p, false, compare) == Result::Original, "invalid constructor arguments");
        Check(pa::Apply<false>(p, false, compare) == Result::Original, "invalid destructor arguments");
        Check(!p.writes && !p.reads && p.calls == 2, "never touch unknown storage");
    }
}
}  // namespace

int main() {
    Section("Property handle array");
    Initialize();
    Release();
    Refuse();
    return Failures();
}
