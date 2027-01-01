#pragma once
namespace rhi { class Surface; }
namespace mirrorbench {
bool enabled();
bool proof();
// Only the API thread can enter this scope, inside the left-eye mirror.
inline thread_local rhi::Surface* left{};
struct Scope {
    rhi::Surface* previous;
    explicit Scope(rhi::Surface* value) : previous(left) { left=value; }
    ~Scope() { left=previous; }
    Scope(const Scope&)=delete;
    Scope& operator=(const Scope&)=delete;
};
} // namespace mirrorbench
