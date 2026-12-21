#include "RenderPacks.h"
#include <cassert>

int main()
{
    using namespace render_cost;
    History h { };
    assert(!h.note(1, 2, 10, 11, true));
    assert(h.note(1, 2, 11, 10, true));
    assert(!h.note(1, 2, 10, 11, false));
    assert(!h.note(1, 2, 11, 10, true));
    assert(!h.note(1, 3, 10, 11, true));
    assert(!h.note(1, 3, 11, 0, true));
    assert(!h.note(1, 3, 0, 11, true));
    assert(!h.note(1, 3, 11, 10, true));
    assert(!h.note(2, 3, 10, 11, true));
    book.reset(1, stamp());
    book.enterScene(1, stamp());
    {
        PackTime scope;
        scope.decision(1, 2, 10, 11, true, false);
    }
    {
        PackTime scope;
        scope.decision(1, 2, 11, 10, true, false);
    }
    assert(packCosts[0].calls == 1 && packCosts[1].calls == 1);
    assert(packCosts[2].calls == 0 && packCosts[3].calls == 0);
}
