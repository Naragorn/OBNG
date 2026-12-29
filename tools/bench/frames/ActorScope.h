#pragma once

#include <cstdint>

namespace obng::bench::heap {
using Form = std::uint32_t;
constexpr Form kUnattributed = 0xFFFFFFFFu;

// A dynamic call scope, not an ownership claim. Never hold a reference
// beyond a single attach call or put a game pointer in the measurements.
class ActorScope {
    Form& current;
    Form saved;

public:
    ActorScope(Form& state, unsigned type, Form id) : current(state), saved(state) {
        if ((type == 0x32 || type == 0x33) && id && id != kUnattributed) current = id;
    }
    ActorScope(const ActorScope&) = delete;
    ActorScope& operator=(const ActorScope&) = delete;
    ~ActorScope() { current = saved; }
};

constexpr Form Key(bool enabled, Form actor, Form caller) {
    return enabled ? (actor ? actor : kUnattributed) : caller;
}
}  // namespace obng::bench::heap
