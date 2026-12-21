#include "Observation.h"
#include <cassert>
#include <limits>

using namespace altar;

int main()
{
    const Reading ok { kNpc, kBase, 0x1234, 0x1234, 12, 21, -90, true, true, true, false, false };
    assert(classify(ok) == State::linked);
    auto value = ok;
    value.pending = true;
    assert(classify(value) == State::pending);
    value.disabled = true;
    assert(classify(value) == State::disabled);
    value = ok;
    value.base = 0;
    assert(classify(value) == State::wrongActor);
    value = ok;
    value.id++;
    assert(classify(value) == State::wrongActor);
    value = ok;
    value.actorCell = 0;
    assert(classify(value) == State::outside);
    value.actorCell = 0x3421;
    assert(classify(value) == State::outside);
    value = ok;
    value.host = false;
    assert(classify(value) == State::unpaired);
    value = ok;
    value.backlink = false;
    assert(classify(value) == State::unpaired);
    value = ok;
    value.active = false;
    assert(classify(value) == State::unpaired);
    value = ok;
    value.z = std::numeric_limits<float>::quiet_NaN();
    assert(classify(value) == State::invalid);
}
