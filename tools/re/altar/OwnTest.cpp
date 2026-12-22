#include "Own.h"
#include <cassert>
#include <initializer_list>

using namespace altar::own;

int main()
{
    // Prior Maborel stays the unowned control.
    for (Word id : { 0x14u, 0x1fc43u, 0x1cb97u })
        assert(owned(id));
    assert(!owned(0x1cb99) && !owned(0));
    assert(route(0x1cb99, 0x4d84b) == Route::original);
    assert(route(0x14, 0x1cb99) == Route::drop && route(0x1cb99, 0x14) == Route::drop);

    Key key { { 7, altar::loop::roomId, 1, 0x14, 1, 0x1fc43, 1 }, 90, 3 };
    const Local now { 7, 2, 1, 1 };
    Contacts c;
    assert(c.observe(0x14, 0x1fc43, false, &key, now) == Route::drop);
    assert(c.observe(0x14, 0x1fc43, true, nullptr, now) == Route::drop);
    assert(c.observe(0x1fc43, 0x14, true, &key, now) == Route::drop);
    assert(c.observe(0x14, 0x1cb97, true, &key, now) == Route::drop);
    assert(c.observe(0x4d84b, 0x1cb99, true, &key, now) == Route::original);
    assert(c.observe(0x14, 0x1fc43, true, &key, { 8, 2, 1, 1 }) == Route::drop);
    assert(c.observe(0x14, 0x1fc43, true, &key, { 7, 0, 1, 1 }) == Route::drop);
    // None of the refusals used up the swing.
    assert(c.observe(0x14, 0x1fc43, true, &key, now) == Route::capture);
    assert(c.observe(0x14, 0x1fc43, true, &key, now) == Route::drop);
    key.swing = 2;
    assert(c.observe(0x14, 0x1fc43, true, &key, now) == Route::drop);
    key.swing = 4;
    assert(c.observe(0x14, 0x1fc43, true, &key, now) == Route::capture);
}
