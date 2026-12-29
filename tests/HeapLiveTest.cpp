#include "Check.h"
#include "../tools/bench/frames/HeapLive.h"

#include <thread>
#include <vector>

namespace {
using namespace obng::bench::heap;

void Bounds() {
    Check(!Inside(0, 100, 8) && !Inside(8, 0, 8), "missing heap");
    Check(!Inside(8, UINT32_MAX, 8), "wrapped region");
    Check(Inside(20, 10, 20) && Inside(20, 10, 29), "interior addresses");
    Check(!Inside(20, 10, 19) && !Inside(20, 10, 30), "outside addresses");
}

void Collisions() {
    Live<4, 4> live;
    live.Acquire(0, 77, 12);
    live.Acquire(2, 0, 12);
    for (H i = 1; i <= 5; ++i) live.Acquire(i, i, 12);
    Check(live.lost == 1, "full live table");
    live.Retire(1);
    live.Retire(2);
    live.Retire(5);
    live.Retire(0);
    Check(live.unmatched == 1, "missing retired allocation");
    live.Acquire(2, 3, 0);
    live.Acquire(1, 3, UINT32_MAX);
    Totals<8> counts;
    live.Snapshot([&](H key, H size) { counts.Add(key, size); });
    Check(counts.bytes == Wide{UINT32_MAX} + 24 && counts.count == 4 && !counts.lost, "64-bit sum");
    unsigned used{};
    for (auto site : counts.sites) {
        if (site.caller) ++used;
        if (site.caller == 3) Check(site.count == 3 && site.bytes == Wide{UINT32_MAX} + 12, "one site");
    }
    Check(used == 2, "recycled addresses");
    Totals<1> full;
    full.Add(5, 1);
    full.Add(6, 2);
    Check(full.lost == 1 && full.count == 2 && full.bytes == 3, "full site table");
}

void Concurrent() {
    Live<64, 64> live;
    std::vector<std::thread> writers;
    for (H t = 1; t <= 4; ++t) {
        writers.emplace_back([&, t] {
            for (H i = 0; i < 10000; ++i) {
                live.Acquire(t, i + t, ~(i + t));
                live.Retire(t);
            }
            live.Acquire(t, t, ~t);
        });
    }
    bool paired = true;
    const auto visit = [&](H key, H bytes) { paired &= key == ~bytes; };
    for (H i = 0; i < 5000; ++i) live.Snapshot(visit);
    for (auto& worker : writers) worker.join();
    H count{};
    live.Snapshot([&](H key, H bytes) { ++count; visit(key, bytes); });
    Check(count == 4 && paired && !live.lost && !live.unmatched, "concurrent reuse and consistent records");
}
}  // namespace

int main() {
    Section("Live game heap diagnostic");
    Bounds();
    Collisions();
    Concurrent();
    return Failures();
}
