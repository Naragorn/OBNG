#include "RenderStates.h"
#include <cassert>

int main()
{
    using namespace render_cost;
    std::int64_t ticks = 1;
    unsigned skipped = 1, calls = 0;
    {
        State<1> ignored(ticks, skipped, calls);
    }
    assert(!states[1].calls);
    book.reset(1, 1);
    book.enterScene(1, 1);
    {
        State<1> observed(ticks, skipped, calls);
        ++calls;
        ++skipped;
        ticks += 13;
    }
    assert(states[1].calls == 1 && states[1].skipped == 1 && states[1].ticks == 13);
    {
        State<2> bad(ticks, skipped, calls);
        calls += 2;
    }
    assert(stateErrors == 1);
}
