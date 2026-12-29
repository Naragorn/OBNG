#include <initializer_list>
#include "Check.h"
#include "../src/engine/render/GrassCompactLogic.h"

namespace gc = obng::engine::render::grass_compact;
namespace gt = gc::gt;
using gc::Register;
using gc::Word;

static bool Ordered() {
    Register input[gt::kCapacity]{}, out[gt::kCapacity];
    for (Word i = 0; i < gt::kCapacity; ++i)
        for (Word j = 0; j < 4; ++j) input[i][j] = float(4*i+j);
    for (Word begin : {0u, 2u, 3u, 7u, 216u}) {
        for (Word count = 1; count <= 12; ++count) {
            const Word end = begin + count;
            for (Word mask = 0; mask < (1u << count); ++mask) {
                std::memset(out, 0xff, sizeof(out));
                bool valid = true;
                const auto mark = [&](Word i, Word lanes) {
                    if (i < 3 || i < begin || lanes > 4 || i + lanes > end) {
                        valid = false;
                        return 0u;
                    }
                    return (mask >> (i - begin)) & ((1u << lanes) - 1);
                };
                const auto change = gc::Pack(begin, end, input, out, mark);
                if (!valid || change.shifted > count || change.removed > count) return false;
                Word dest = begin, first = end;
                for (Word i = begin; i < end; ++i) {
                    if (i >= 3 && (mask & (1u << (i - begin)))) {
                        if (i < first) first = i;
                        continue;
                    }
                    const auto& actual = dest < first ? input[dest] : out[dest];
                    if (std::memcmp(actual, input[i], sizeof(Register))) return false;
                    ++dest;
                }
                if (change.removed != end-dest || change.shifted != dest-first) return false;
                if (change.removed && change.first != first) return false;
                for (Word i = 0; i < 3; ++i) if (!std::isnan(out[i][0])) return false;
            }
        }
    }
    return true;
}

static void Shapes() {
    static float stream[gt::kCapacity * 40 * 4]{};
    static std::uint16_t indices[gt::kCapacity * 60]{};
    for (Word stride : {30u, 40u}) {
        const auto shape = gt::Layout(stride * gt::kCapacity);
        for (Word bytes : {8u, 12u, 16u}) {
            const Word last = gt::kCapacity * stride * bytes / 4 - 1;
            Check(gc::Repeated(stream, stride, bytes), "identical per-group streams pass");
            stream[last] = -0.0f;
            Check(!gc::Repeated(stream, stride, bytes), "even the last signed zero must match");
            stream[last] = 0;
        }
        const Word step = shape.triangles * 3;
        for (Word i = 0; i < gt::kCapacity * step; ++i)
            indices[i] = static_cast<std::uint16_t>(i / step * stride + (i % step) % stride);
        Check(gc::SameIndices(indices, shape), "identical triangle order passes");
        ++indices[step * 7];
        Check(gt::IndependentIndices(indices, shape) && !gc::SameIndices(indices, shape),
              "independent groups with different corners can trim but cannot move");
    }
    Check(!gc::Repeated(nullptr, 30, 8) && !gc::Repeated(stream, 39, 8) &&
          !gc::Repeated(stream, 40, 4) && !gc::SameIndices(indices, {30, 20, 1}), "reject unknown layouts");
}

static bool Lanes() {
    Register c[20]{}, p[4]{};
    c[2][0] = c[2][1] = c[2][2] = 1;
    c[5][2] = 7000;
    c[5][3] = 1000;
    Word seed = 193;
    auto random = [&]() {
        seed = 1664525u * seed + 1013904223u;
        return float(seed >> 8) / 8388608.0f - 1;
    };
    for (Word trial = 0; trial < 24000; ++trial) {
        for (Word i = 9; i < 13; ++i)
            for (Word j = 0; j < 4; ++j) c[i][j] = random() * (j == 3 ? 1000 : 1);
        c[4][2] = random()*128;
        const auto view = gt::Project(c, 222);
        for (auto& r : p)
            for (Word j = 0; j < 4; ++j) r[j] = random() * (j == 3 ? 100 : 6000);
        if (trial % 8 == 3) p[trial % 3][trial % 4] = NAN;
        if (trial % 7 == 1) p[trial % 4][0] = INFINITY;
        if (trial % 5 == 0) p[1][3] = -101;
        Word expected = 0;
        for (Word i = 0; i < 4; ++i) expected |= Word(gc::Hidden(view, p[i])) << i;
        if (gc::HiddenFour(view, p) != expected) return false;
        Register rows[4];
        const auto bound = gc::Bounded(view, rows);
        const auto bits = gc::HiddenFour(bound, p);
        if (bits & ~expected) return false;
        for (Word i = 0; i < 4; ++i) {
            if (gc::Hidden(bound, p[i]) != bool(bits & (1u << i))) return false;
            c[9+i][3] = rows[i][3] + ((trial & (1u << i)) ? 7.999f : -7.999f);
        }
        if (bits & ~gc::HiddenFour(gt::Project(c, 222), p)) return false;
    }
    return true;
}

static void Projection() {
    Register c[gt::kCapacity + 20]{}, packed[gt::kCapacity]{};
    c[2][0] = c[2][1] = c[2][2] = 1;
    c[5][2] = 7000;
    c[5][3] = 1000;
    c[9][0] = 1;
    c[11][2] = 1;
    c[12][3] = 100;
    c[22][0] = c[23][0] = c[24][0] = 250;
    c[23][3] = -50;
    c[24][3] = 50;
    c[26][2] = 9000;
    const gt::Shape mesh{30, 10, 100};
    const auto plan = gc::Plan({60, 60}, mesh, c, packed);
    Check(plan.first == 3 && plan.removed == 2 && plan.shifted == 3 && packed[3][3] == 50,
          "leave c22 alone, respect signed scale and remove a faded interior group");
    Register rows[4];
    const auto exact = gt::Project(c, mesh.extent);
    const auto bound = gc::Bounded(exact, rows);
    const Register edge{280, 0, 0, 0}, far{0, 0, 8375, 0};
    Check(gc::Hidden(exact, edge) && !gc::Hidden(bound, edge), "keep uncertain clip-plane groups");
    Check(gc::Hidden(exact, far) && !gc::Hidden(bound, far), "keep uncertain zero-fade groups");
    c[4][2] = 100;
    Check(gc::Plan({60, 60}, mesh, c, packed).removed == 1, "wind can move a group back into view");
    Check(!gc::Plan({1, 60}, mesh, c, packed).removed && !gc::Plan({60, 61}, mesh, c, packed).removed &&
          !gc::Plan({60, 2280}, mesh, c, packed).removed && !gc::Plan({60, 60}, mesh, nullptr, packed).removed,
          "refuse partial ranges, overflow and missing constants");
    c[2][2] = 0;
    Check(!gc::Plan({60, 60}, mesh, c, packed).removed, "unknown scale semantics retain the original range");
}

int main() {
    Section("Moving repeated grass groups without changing draw order");
    Check(Ordered(), "all masks through twelve groups, nonzero starts, tail and register boundaries");
    Shapes();
    Check(Lanes(), "four-lane decisions match the scalar bound with invalid lanes and both scale signs");
    Projection();
    return Failures();
}
