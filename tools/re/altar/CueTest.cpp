#include "Cue.h"
#include <cassert>

int main()
{
    using namespace altar::cue;
    int refs[12] {};
    Partner a {refs, refs+1, refs+2, refs+3};
    Partner b {refs+4, refs+5, refs+6, refs+7};
    Stamp original {a, b, {1, 2, 3, 4}, 5};
    auto next = original;
    assert(current(original, next));
    Ticket ticket;
    ticket.publish(original);
    ticket.observe(original.local);
    assert(!ticket.claim(4));
    assert(ticket.claim(5));
    assert(!ticket.claim(5));
    ticket.publish(original);
    ticket.observe({1, 3, 3, 4});
    assert(!ticket.claim(5));
    ticket.publish(original);
    ticket.observe({});
    assert(!ticket.claim(5));
    assert(!ticket.claim(0));
    next.target.process = refs+8;
    assert(!current(original, next));
    next = original;
    next.player.host = nullptr;
    assert(!current(original, next));
    assert(!current(next, next));
    next = original;
    ++next.local.epoch;
    assert(!current(original, next));
    next = original;
    ++next.swing;
    assert(!current(original, next));
    next = original;
    next.local.target = 0;
    assert(!current(next, next));

    Listener valid {refs, 42, true};
    Listener pair[] {valid, {refs+1, 43, true}};
    assert(matches(pair, 2));
    assert(!matches(nullptr, 2));
    assert(!matches(pair, 1));
    assert(!matches(pair, 3));
    pair[1].expired = true;
    assert(matches(pair, 2));
    pair[0].expired = true;
    assert(!matches(pair, 2));
    pair[0].expired = pair[1].expired = false;
    pair[1].supported = false;
    assert(!matches(pair, 2));
    pair[1] = valid;
    assert(!matches(pair, 2));
    pair[1] = {nullptr, 43, true};
    assert(!matches(pair, 2));
    pair[1] = {refs+1, 0, true};
    assert(!matches(pair, 2));
}
