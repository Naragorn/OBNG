#pragma once

// The API thread knows the engine pass. Do not have the Vulkan worker
// read a live shader global after the game has already changed it.
namespace scenetrace {
inline unsigned& current() {
    static thread_local unsigned value{};
    return value;
}

struct Scope {
    unsigned previous;
    explicit Scope(unsigned pass) : previous(current()) {
        current() = pass < 419 ? pass + 1 : 0;
    }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
    ~Scope() { current() = previous; }
};
} // namespace scenetrace
