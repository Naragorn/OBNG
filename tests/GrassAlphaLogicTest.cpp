#include "Check.h"
#include "../src/engine/render/GrassAlphaLogic.h"

namespace ga = obng::engine::render::grass_alpha;

static bool Rewrite() {
    ga::Word in[ga::kOriginal]{}, out[ga::kPatched]{};
    for (ga::Word i = 0; i < ga::kOriginal; ++i) in[i] = i;
    if (ga::Transform(in, out) != ga::kPatched) return false;
    ga::Word i{};
    const auto range = [&](ga::Word start, ga::Word end) {
        while (start < end)
            if (out[i++] != start++) return false;
        return true;
    };
    if (!range(0, 99) || !range(107, 111) || !range(137, 141)) return false;
    // CMP uses the sign of the original subtraction, including equality.
    if (out[i++] != 0x04000058u || out[i++] != 0x800f0003u || out[i++] != 0x80ff0000u ||
        out[i++] != 0xa0000000u || out[i++] != 0xa0550000u ||
        out[i++] != 0x01000041u || out[i++] != 0x800f0003u) return false;
    return range(99, 107) && range(111, 137) && range(141, 145) && range(150, 155) &&
           out[i++] == 0x02000001u && out[i++] == 156 && out[i++] == 158 &&
           range(159, 163) && i == ga::kPatched;
}

int main() {
    Section("Stock grass alpha shader");
    ga::Word in[ga::kOriginal]{}, out[ga::kPatched]{};
    out[0] = 123;
    Check(!ga::Build(in, out) && out[0] == 123, "refuse same-size foreign program without writing");
    Check(Rewrite(), "preserve all RGB operands and the fade after the early kill");
    return Failures();
}
