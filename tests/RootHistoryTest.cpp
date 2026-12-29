#include "Check.h"
#include "../tools/bench/frames/RootHistory.h"

#include <thread>

namespace {
using namespace obng::bench::roots;
void Lifetimes() {
    History<5, 1, 2> h;
    Id clocks{};
    auto clock = [&] { return ++clocks + 100; };
    h.Free(1, clock);
    Check(!h.Remember(0, 5, 2) && !h.Remember(1, 0, 3) && !clocks, "null, unrelated free");
    const auto a = h.Remember(1, 11, 3);
    const auto b = h.Remember(2, 22, 4);
    Check(a && b && a != b && !h.Remember(3, 33, 5) && h.lost == 1, "full bucket refuses");
    Check(h.Remember(1, 11, 7) == a && !h.conflicts, "repeated model");
    Check(h.Remember(1, 33, 8) == a && h.conflicts == 1, "owner mismatch counted");
    h.Drop(0, 11, 9);
    h.Drop(a, 0, 16);
    h.Drop(b, 2, 18);
    h.Drop(b, 3, 19);
    h.Free(1, clock);
    h.Free(1, clock);
    const auto c = h.Remember(1, 33, 200);
    Check(h.Remember(2, 22, 0) == b && c && c != a, "generation and collision chain");
    h.Free(2, clock);
    unsigned total{};
    h.Snapshot([&](Id token, Record r) {
        if (token == a) Check(r.form == 11 && r.created == 3 && r.drop == 16 && !r.remaining && r.freed == 101, "last owner");
        if (token == b) Check(r.form == 22 && r.remaining == 2 && r.drop == 18 && r.freed == 102, "delayed release");
        if (token == c) Check(r.form == 33 && !r.freed && !r.drop && r.created == 200, "new model");
        ++total;
    });
    Check(total == 3 && h.duplicateDrops == 1 && clocks == 2, "one record per model");
    h.Free(1, clock);
    Check(h.Remember(4, 44, 0) && !h.Remember(5, 55, 9) && h.lost == 2, "full history refuses");
}

void Threads() {
    History<1000, 1, 4> h;
    auto work = [&](Id id) {
        for (Id i = 0; i < 500; ++i) {
            const auto n = h.Remember(id, id, 1);
            h.Drop(n, 0, 2);
            h.Free(id, [] { return 3; });
        }
    };
    std::thread a(work, 1), b(work, 2);
    a.join();
    b.join();
    Id total{};
    h.Snapshot([&](Id, Record r) { if (r.created == 1 && r.drop == 2 && r.freed == 3) ++total; });
    Check(total == 1000 && !h.lost && !h.conflicts && !h.duplicateDrops, "parallel owners in the same bucket");
}
}  // namespace

int main() {
    Section("Actor model lifetimes");
    Lifetimes();
    Threads();
    return Failures();
}
