#include "AlphaMode.h"
#include <cassert>
#include <initializer_list>

namespace benchalpha {
bool enabled() { return true; }
}

int main() {
    using namespace benchalpha;
    for (const auto function : {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 261u, ~0u}) {
        for (const bool test : {false, true}) {
            const unsigned baseline = test && function != 8;
            assert(mode(false, test, function) == baseline);
            const auto specialized = key(test, function);
            assert(bool(specialized) == bool(baseline));
            assert((specialized == 1 ? function : specialized) == (baseline ? function : 0));
            assert((specialized > 1) == (test && (function == 5 || function == 7)));
            generic() = true;
            assert(key(test, function) == baseline);
            generic() = false;
        }
    }
}
