#include "Live.h"
#include <cassert>
#include <limits>

using namespace altar;

int main()
{
    const Request move { 37, 2, 2, 345, 476, -153 };
    const Request start { 37, 1, 1, 0, 0, 0 };
    const Request finish { 37, 3, 3, 0, 0, 0 };
    const Gate clear { true, false, false, 1, 0, 0 };
    const Gate held { true, true, true, 2, 4, 0 };
    assert(decide(clear, start, 37, 1) == Action::freeze);
    assert(decide(held, start, 37, 1) == Action::reject);
    assert(decide(clear, move, 37, 2) == Action::reject);
    assert(decide(held, move, 37, 2) == Action::send);
    assert(decide(held, move, 39, 2) == Action::reject);
    assert(decide(held, move, 37, 3) == Action::reject);
    assert(decide(held, finish, 37, 3) == Action::release);
    assert(decide(clear, finish, 37, 3) == Action::reject);
    auto other = held;
    other.owns = false;
    assert(decide(other, finish, 37, 3) == Action::reject);
    assert(decide(other, move, 37, 2) == Action::reject);
    other = held;
    other.same = false;
    assert(decide(other, move, 37, 2) == Action::reject);
    other = held;
    other.valid = false;
    assert(decide(other, move, 37, 2) == Action::reject);
    assert(decide(other, finish, 37, 3) == Action::release);
    other = held;
    other.mode = 3;
    assert(decide(other, move, 37, 2) == Action::reject);
    other = held;
    other.next = 1;
    assert(decide(other, move, 37, 2) == Action::reject);
    assert(decide(other, finish, 37, 3) == Action::reject);
    other = clear;
    other.first = 1;
    assert(decide(other, start, 37, 1) == Action::reject);
    auto wrong = move;
    wrong.x = std::numeric_limits<float>::quiet_NaN();
    assert(decide(held, wrong, 37, 2) == Action::reject);
    wrong = move;
    wrong.z = 0;
    assert(decide(held, wrong, 37, 2) == Action::reject);
    wrong = move;
    wrong.op = 22;
    assert(decide(held, wrong, 37, 2) == Action::reject);
}
