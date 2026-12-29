#pragma once
#include <cstdint>

// Pure primitive ranges for a diagnostic replay. No scene pointers or GPU state.
namespace parts {
struct Range {
    std::uint32_t offset{}, count{};
};

struct Plan {
    Range ranges[4]{};
    bool valid{};
};

constexpr Plan Split(bool strip, std::uint32_t start, std::uint32_t count) {
    // Triangle strips must start each replay on the original winding.
    const std::uint64_t stride = strip ? 1 : 3;
    const std::uint64_t step = strip ? 2 : 1;
    const std::uint64_t units = count / step;
    if (units < 4 || start + count*stride + (strip ? 2 : 0) > 0x100000000ull) return {};
    Plan plan{};
    std::uint64_t first = 0;
    for (unsigned i = 0; i != 4; ++i) {
        const auto end = i == 3 ? count : ((i+1)*units/4)*step;
        plan.ranges[i] = {static_cast<std::uint32_t>(first*stride), static_cast<std::uint32_t>(end-first)};
        first = end;
    }
    plan.valid = true;
    return plan;
}

struct Result {
    std::uint64_t extraArea{}, extraPrimitives{};
    unsigned runs{};
    bool valid{};
};

template<class T>
constexpr Result Compare(const Plan& plan, T area, T passing, const T* raw, const T* kept) {
    if (!plan.valid) return {};
    Result result{};
    bool previous = false;
    std::uint64_t all = 0, live = 0;
    for (unsigned i = 0; i != 4; ++i) {
        if (kept[i] > raw[i]) return {};
        all += raw[i];
        live += kept[i];
        if (passing && !kept[i]) {
            result.extraArea += raw[i];
            result.extraPrimitives += plan.ranges[i].count;
        }
        if (kept[i] && !previous) ++result.runs;
        previous = kept[i] != 0;
    }
    if (all != area || live != passing) return {};
    result.valid = true;
    return result;
}
}  // namespace parts
