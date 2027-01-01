#include "FogLogic.h"
#include <cassert>

// The optimized and original paths must select the same computation.
// Distinguish disabled, interpolated, linear, exponential and unknown table modes.
static auto selectPath(std::uint8_t key, bool enabled, std::uint32_t table) {
    if ((key & 16) || (!(key & 32) && !enabled)) return std::uint64_t{0};
    return std::uint64_t{1} + ((key & 32) ? 0 : table);
}

int main() {
    using namespace benchfog;
    for (bool tagged : {false,true}) for (bool reference : {false,true}) {
        for (bool enabled : {false,true}) for (std::uint32_t table : {0u,1u,2u,3u,9u,UINT32_MAX}) {
            for (std::uint16_t alpha=0; alpha<256; ++alpha) {
                auto k = key(static_cast<std::uint8_t>(alpha), tagged, reference, enabled, table);
                if (alpha >= 16 || !tagged || reference) assert(k == alpha);
                if (alpha >= 16) continue;
                assert((k & 15) == alpha);
                assert(selectPath(k,enabled,table) == selectPath(0,enabled,table));
                if (tagged && !reference) {
                    if (!enabled) assert(k == (alpha | Disabled));
                    else if (!table) assert(k == (alpha | Vertex));
                    else assert(k == alpha);
                }
            }
        }
    }
    std::string pattern = "abc abc";
    assert(!substitute(pattern,"abc","def"));
    assert(!substitute(pattern,"absent","def"));
    assert(pattern == "abc abc");
    assert(substitute(pattern,"c a","X") && pattern == "abXbc");
    assert(specialize(pattern).empty());
}
