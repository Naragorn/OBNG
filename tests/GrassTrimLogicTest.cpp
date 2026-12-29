#include "Check.h"
#include "../src/engine/render/GrassTrimLogic.h"

namespace gt = obng::engine::render::grass_trim;

static bool Exhaustive() {
    for (unsigned n = 1; n <= 12; ++n) {
        for (unsigned mask = 0; mask < (1u << n); ++mask) {
            unsigned probed = 0;
            bool valid = true;
            auto hidden = [&](unsigned i) {
                if (i >= n || (probed & (1u << i))) valid = false;
                probed |= 1u << i;
                return !(mask & (1u << i));
            };
            const auto r = gt::Trim({17, n * 10}, 10, n, hidden);
            if (!valid || r.start < 17 || (r.start-17)%30 || r.count%10) return false;
            const auto first = (r.start-17)/30, stop = first + r.count/10;
            if (stop > n || bool(mask) != bool(r.count)) return false;
            if (!r.count) continue;
            if (!(mask & (1u << first)) || !(mask & (1u << (stop-1)))) return false;
            for (unsigned i = 0; i < n; ++i)
                if ((mask & (1u << i)) && (i < first || i >= stop)) return false;
        }
    }
    return true;
}

static void Streams();
static void Visibility();

int main() {
    Section("Conservative grass range");
    Check(Exhaustive(), "one ordered span for every mask up to twelve groups");
    unsigned calls = 0;
    auto never = [&](unsigned) { ++calls; return true; };
    Check(gt::Trim({0, 4}, 0, 2, never).count == 4 &&
          gt::Trim({0, 4}, 2, 0, never).count == 4 &&
          gt::Trim({0, 5}, 2, 2, never).count == 5 &&
          gt::Trim({0, 6}, 0x80000003u, 2, never).count == 6 &&
          gt::Trim({0xfffffff5u, 4}, 2, 2, never).count == 4 &&
          !calls, "reject malformed, partial or overflowing ranges before accessing a group");
    Streams();
    Visibility();
    return Failures();
}

static void Streams() {
    constexpr unsigned n = gt::kCapacity * 30;
    static float p[3*n]{}, rgba[4*n]{}, ids[n]{};
    static std::uint16_t index[n]{};
    for (unsigned i = 0; i < n; ++i) {
        ids[i] = float(i / 30);
        index[i] = std::uint16_t(i);
    }
    p[0] = 3; p[1] = -4; p[2] = 10;
    Check(gt::Layout(9120).triangles == 20 && gt::Layout(n).triangles == 10 &&
          !gt::Layout(n+1).triangles, "known static layouts only");
    Check(gt::Extent(n, p, rgba, ids) == 20, "XY rotation and height both count");
    ids[n-1] += 0.125f;
    Check(!gt::Extent(n, p, rgba, ids), "refuse even a single fractional selector");
    ids[n-1] = 227;
    rgba[3] = 1.1f;
    Check(!gt::Extent(n, p, rgba, ids), "wind multiplier exceeds bound");
    rgba[3] = 0;
    p[2] = NAN;
    Check(!gt::Extent(n, p, rgba, ids) && !gt::Extent(n, nullptr, rgba, ids), "reject missing and nonfinite positions");
    Check(gt::IndependentIndices(index, gt::Layout(n)), "complete indexed groups");
    index[30] = 29;
    Check(!gt::IndependentIndices(index, gt::Layout(n)), "reject back reference");
    index[30] = 60;
    Check(!gt::IndependentIndices(index, gt::Layout(n)), "reject forward reference");
}

static void Visibility() {
    gt::Register c[248]{};
    gt::Shape mesh{30, 10, 10};
    c[2][0] = c[2][1] = c[2][2] = 1;
    c[5][2] = 7000; c[5][3] = 1000;
    c[9][0] = c[10][1] = c[11][2] = 1;
    c[12][3] = 100;
    auto first = [&]() { return gt::Plan({0, 10}, mesh, c).count; };
    c[20][0] = 185;
    Check(!first(), "whole group beyond right edge");
    c[9][3] = -20;
    Check(first() == 10, "re-evaluate the other eye even at the same instance");
    c[9][3] = 0;
    c[4][2] = 20; c[4][0] = 1;
    Check(first() == 10, "wind envelope can enter the view");
    c[4][2] = 0; c[20][3] = -100;
    Check(first() == 10, "instance scale expands the envelope");
    c[20][3] = 0; c[20][0] = 0; c[20][2] = 8100;
    Check(first() == 10, "keep transition and precision margin");
    c[20][2] = 8500;
    Check(!first(), "zero alpha even at the nearest corner");
    c[21][2] = c[22][2] = 8500;
    auto third = gt::Plan({0, 30}, mesh, c);
    Check(third.start == 60 && third.count == 10, "c22 literal can still be visible");
    c[9][3] = 10000;
    Check(!gt::Plan({0, 30}, mesh, c).count, "both readings of c22 outside");
    c[12][3] = NAN;
    Check(first() == 10, "nonfinite projection refuses");
    c[12][3] = 100;
    c[5][3] = 0;
    Check(first() == 10, "unsupported fade refuses");
    c[5][3] = 1000;
    c[20][1] = INFINITY;
    Check(first() == 10 && gt::Plan({1, 10}, mesh, c).count == 10 &&
          gt::Plan({0, 2290}, mesh, c).count == 2290, "reject invalid center, offset and capacity");
}
