#pragma once
#include <cstdint>

namespace stereo_plan {
struct Limits {
    bool multiview;
    uint32_t views, sets, dynamic, perStage, total, push;
    bool supported() const {
        return multiview && views >= 2 && sets >= 3 && dynamic >= 8 &&
               perStage >= 8 && total >= 8 && push >= 4;
    }
};

// Bounded lookahead. Neither input may be sorted, skipped or duplicated.
// The right layer is layer zero so that the last eye leaves the ordinary
// engine attachments in exactly the state expected by later passes.
enum Mask : uint32_t { right = 1, left = 2, both = 3 };

template<class Match, class Draw>
inline void merge(uint32_t n, uint32_t m, Match equal, Draw emit) {
    constexpr uint32_t window = 16;
    uint32_t i = 0, j = 0;
    while (i < n && j < m) {
        if (equal(i,j)) {
            emit(both,i,j);
            ++i;
            ++j;
            continue;
        }
        bool advanceRight = false, advanceLeft = false;
        for (uint32_t gap = 1; gap <= window; ++gap) {
            if (i+gap < n && equal(i+gap,j)) {
                advanceLeft = true;
                break;
            }
            if (j+gap < m && equal(i,j+gap)) {
                advanceRight = true;
                break;
            }
        }
        if (!advanceRight) {
            emit(left,i,j);
            ++i;
        }
        if (!advanceLeft) {
            emit(right,i,j);
            ++j;
        }
    }
    while (i < n) { emit(left,i,j); ++i; }
    while (j < m) { emit(right,i,j); ++j; }
}
} // namespace stereo_plan
