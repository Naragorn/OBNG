#pragma once

#include <bit>
#include "GrassCompactLogic.h"

namespace obng::engine::render::grass_compact {

struct Decision {
    gt::Range keep{};
    Change plan{};
    Register packed[gt::kCapacity];

    void Calculate(Word count, gt::Shape mesh, const Register* c) {
        keep = gt::Plan({0, count}, mesh, c);
        plan = Plan(keep, mesh, c, packed);
    }

    bool Same(const Decision& rhs) const {
        return keep.start == rhs.keep.start && keep.count == rhs.keep.count &&
               plan.first == rhs.plan.first && plan.shifted == rhs.plan.shifted &&
               plan.removed == rhs.plan.removed &&
               (!plan.shifted || !std::memcmp(packed + plan.first, rhs.packed + plan.first,
                                               plan.shifted * sizeof(Register)));
    }
};

// One set can hold both views. The hash selects a small set to inspect,
// never permission to use a result. No pointer or resource ownership.
class Cache {
    struct Entry {
        Decision decision;
        Word groups{}, triangles{};
        float extent{}, wind{}, farSquared{};
        Register rows[4], positions[gt::kCapacity];

        bool Matches(Word n, Word step, const gt::Projection& v, const Register* p, gt::Range keep) const {
            return groups == n && triangles == step && decision.keep.start == keep.start &&
                   decision.keep.count == keep.count && extent == v.extent && wind == v.wind &&
                   farSquared == v.farSquared && !std::memcmp(rows, v.rows, sizeof(rows)) &&
                   !std::memcmp(positions, p, n * sizeof(Register));
        }

        void Set(Word n, Word step, const gt::Projection& v, const Register* p) {
            groups = n;
            triangles = step;
            extent = v.extent;
            wind = v.wind;
            farSquared = v.farSquared;
            std::memcpy(rows, v.rows, sizeof(rows));
            std::memcpy(positions, p, n * sizeof(Register));
        }
    };
    static constexpr Word ways = 4;
    struct Set {
        Entry entries[ways];
        Word next{};
    };
    Set sets[48];

    static Word Index(const Register& p) {
        Word h = std::bit_cast<Word>(p[0]) * 0x9e3779b9u;
        h ^= std::bit_cast<Word>(p[1]) * 0x85ebca6bu;
        return (h ^ (h >> 16)) % 48;
    }

public:
    // The visibility test uses the worst wind excursion, independent of
    // phase. Recheck all validity gates even for a stationary view.
    const Decision* FindOrBuild(Word count, gt::Shape mesh, const Register* c, bool& reused) {
        reused = false;
        const Word step = mesh.triangles;
        if (!count || (step != 10 && step != 20) || count > step * gt::kCapacity || count % step)
            return nullptr;
        const auto exact = gt::Project(c, mesh.extent);
        if (!exact.rows) return nullptr;
        const auto keep = gt::Projected({0, count}, mesh, c, exact);
        Register rows[4];
        const auto view = Bounded(exact, rows);
        const auto n = count / step;
        const auto* positions = c + 20;
        Set& set = sets[Index(positions[0])];
        for (const auto& entry : set.entries) {
            if (entry.Matches(n, step, view, positions, keep)) {
                reused = true;
                return &entry.decision;
            }
        }
        auto& entry = set.entries[set.next];
        set.next = (set.next + 1) % ways;
        entry.Set(n, step, view, positions);
        entry.decision.keep = keep;
        entry.decision.plan = Plan(keep, mesh, c, entry.decision.packed, view);
        return &entry.decision;
    }
};
static_assert(sizeof(Cache) <= 1440 * 1024);

}  // namespace obng::engine::render::grass_compact
