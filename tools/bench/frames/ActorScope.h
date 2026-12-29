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

// Full mode takes 1, focus mode takes exactly eight uppercase hex digits.
// Return zero for invalid input or absent focus, keeping both keys reserved.
constexpr Form Focus(const char* text, unsigned length) {
    if (!text || length != 8) return 0;
    Form value{};
    for (unsigned i = 0; i < length; ++i) {
        const auto c = text[i];
        if (c >= '0' && c <= '9') value = (value << 4) + (c - '0');
        else if (c >= 'A' && c <= 'F') value = (value << 4) + (c - 'A') + 10;
        else return 0;
    }
    return value == kUnattributed ? 0 : value;
}

constexpr Form Key(bool enabled, Form actor, Form caller, Form focus = 0) {
    if (enabled && focus) return actor == focus ? caller : kUnattributed;
    return enabled ? (actor ? actor : kUnattributed) : caller;
}
}  // namespace obng::bench::heap
