#include "RenderSlots.h"
#include <cassert>

int main()
{
    using namespace render_cost;
    unsigned n = 0;
    book.reset(1, stamp());
    book.enterScene(1, stamp());
    {
        Scope layer(Skin);
        const auto result = timed(14, [&] {
            timed(11, [&] { ++n; });
            return ++n;
        });
        assert(result == 2 && n == 2);
        assert(slots[1][4].calls == 1 && !slots[1][1].calls);
    }
    {
        Scope layer(Plain);
        timed(15, [&] { ++n; });
        timed(19, [&] { ++n; });
        assert(slots[0][5].calls == 1 && n == 4);
    }
    book.exitScene(1, stamp());
    timed(15, [&] { ++n; });
    assert(n == 5 && slots[0][5].calls == 1);
}
