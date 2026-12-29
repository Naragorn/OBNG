#include "Check.h"
#include "../tools/bench/FoliageParts.h"

static bool Ranges(bool strip) {
    for (unsigned n = 0; n != 20000; ++n) {
        const auto plan = parts::Split(strip, 11, n);
        if (plan.valid != (n >= (strip ? 8u : 4u))) return false;
        if (!plan.valid) continue;
        unsigned next = 0;
        for (const auto& r : plan.ranges) {
            if (!r.count || r.offset != next * (strip ? 1u : 3u)) return false;
            if (strip && r.offset % 2) return false;
            next += r.count;
        }
        if (next != n) return false;
    }
    return true;
}

static bool Survivors() {
    const auto plan = parts::Split(false, 0, 40);
    unsigned raw[] = {2, 4, 8, 16};
    for (unsigned mask = 0; mask != 16; ++mask) {
        unsigned kept[4]{}, total = 0, skipped = 0, ranges = 0;
        for (unsigned i = 0; i != 4; ++i) {
            if (mask & (1u << i)) {
                kept[i] = 1;
                ++total;
                if (i == 3 || !(mask & (2u << i))) ++ranges;
            } else if (mask) skipped += raw[i];
        }
        const auto result = parts::Compare(plan, 30u, total, raw, kept);
        if (!result.valid || result.extraArea != skipped || result.runs != ranges ||
            result.extraPrimitives != (mask ? (4-total)*10 : 0)) return false;
    }
    return true;
}

int main() {
    Section("Sampled foliage ranges");
    Check(Ranges(false) && Ranges(true), "preserve winding and cover every primitive exactly once");
    Check(parts::Split(false, 0xfffffff4u, 4).valid && !parts::Split(false, 0xfffffff5u, 4).valid,
          "reject a list with an unaddressable index");
    Check(parts::Split(true, 0xfffffff6u, 8).valid && !parts::Split(true, 0xfffffff7u, 8).valid,
          "account for both extra vertices in a strip");
    Check(!parts::Split(false, 0, 0xffffffffu).valid, "multiplication must not wrap");
    Check(Survivors(), "all four-way survival masks including disjoint ranges and empty parents");
    const auto plan = parts::Split(true, 0, 9);
    const unsigned raw[] = {1, 2, 3, 4}, kept[] = {1, 2, 0, 0}, bad[] = {2, 1, 0, 0};
    Check(!parts::Compare(plan, 9u, 3u, raw, kept).valid &&
          !parts::Compare(plan, 10u, 2u, raw, kept).valid &&
          !parts::Compare(plan, 10u, 3u, raw, bad).valid &&
          !parts::Compare({}, 10u, 3u, raw, kept).valid, "fail closed if either sum or a subset is impossible");
    return Failures();
}
