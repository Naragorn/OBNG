#include "RenderCost.h"

#include <cassert>

using namespace render_cost;

int main()
{
    Book book { };
    // An unrelated pass is ignored. Recursive scene visits stay inside the outermost call.
    assert(!book.active());
    book.start(1000, 100);
    book.enterScene(2, 110);
    book.enterScene(3, 112);
    book.exitScene(3, 115);
    assert(book.active());
    const auto scene = book.enter(Driver, 120);
    const auto driver = book.enter(Finish, 150);
    const auto finish = book.enter(Record, 160);
    const auto record = book.enter(Skin, 170);
    book.leave(record, 190);
    book.leave(finish, 200);
    book.leave(driver, 215);
    book.leave(scene, 220);
    book.exitScene(2, 230);
    assert(!book.active());
    book.enterScene(1, 240);
    book.exitScene(1, 250);
    const auto& group = book.rows[1];
    assert(group.ticks[Scene] == 30 && group.calls[Scene] == 2);
    assert(group.ticks[Driver] == 35 && group.ticks[Finish] == 25);
    assert(group.ticks[Record] == 20 && group.ticks[Skin] == 20);
    assert(group.total() == 130);
    assert(!book.start(2000, 300));
    assert(!book.detailed());
    book.enterScene(4, 310);
    book.exitScene(4, 320);
    assert(book.rows[0].total() == 10);
    for (unsigned i = 2; i < Block; ++i) {
        assert(!book.start(1000 + i * 1000, 100 + i * 200));
    }
    assert(book.start(1000 + Block * 1000, 100 + Block * 200));
    assert(book.rows[0].frames == Block / 2 && book.rows[1].frames == Block / 2);
    book.reset(17000, 3300);
    assert(!book.rows[0].frames && !book.rows[1].total());
    book.enterScene(1, 3350);
    book.start(18000, 3500);
    assert(book.errors && !book.active());
}
