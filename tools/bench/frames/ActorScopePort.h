#pragma once

#include <cstddef>

#include "ActorScope.h"

// Harness-only diagnostics. Steam 1.2.416, also named in PC1.2.1 TES.cpp,
// TESObjectREFR.cpp and TESNPC.cpp. Attach reads its first parameter at
// 0x00441EF6 and returns with ret 10h at 0x00442406. Load3D calls the base
// through the slot at 0x004E4104 and returns at 0x004E4679. Clone3D takes
// one reference (ret 4 at 0x00521B21). Form header as in Arena.cpp and
// OBVR GameAddresses. No patched instruction has a relative operand.
namespace obng::bench::scopes {
using H = heap::Form;
using Byte = std::uint8_t;
constexpr H kAttach = 0x00441EF0, kLoad = 0x004E4080, kClone = 0x00521A40;
constexpr Byte attachBytes[]{0x83, 0xEC, 8, 0x53, 0x55, 0x56};
constexpr Byte loadBytes[]{0x6A, 0xFF, 0x68, 0xAB, 0x5C, 0x9B, 0};
constexpr Byte cloneBytes[]{0x6A, 0xFF, 0x68, 0x9B, 0x82, 0x9C, 0};
using AttachFn = void(__thiscall*)(H, H, H, H, H);
using LoadFn = H(__thiscall*)(H);
using CloneFn = H(__thiscall*)(H, H);

inline AttachFn attach{};
inline LoadFn load{};
inline CloneFn clone{};
inline thread_local H active{};
inline void (*loaded)(H, H){};

struct Header {
    H vtable;
    Byte type, pad[3];
    H flags, id;
};
static_assert(offsetof(Header, type) == 4 && offsetof(Header, id) == 12 && sizeof(Header) == 16);

inline H Actor(H ref) {
    const auto* form = reinterpret_cast<const Header*>(ref);
    return form && (form->type == 0x32 || form->type == 0x33) ? form->id : 0;
}

inline heap::ActorScope Enter(H ref) {
    const auto* form = reinterpret_cast<const Header*>(ref);
    return heap::ActorScope(active, form ? form->type : 0, form ? form->id : 0);
}

inline void __fastcall Attach(H self, H, H ref, H cell, H object, H moved) {
    const auto guard = Enter(ref);
    attach(self, ref, cell, object, moved);
}

inline H __fastcall Load(H ref, H) {
    const auto guard = Enter(ref);
    const auto id = loaded ? Actor(ref) : 0;
    const H model = load(ref);
    if (id && model) loaded(id, model);
    return model;
}

inline H __fastcall Clone(H self, H, H ref) {
    const auto guard = Enter(ref);
    const auto id = loaded ? Actor(ref) : 0;
    const H model = clone(self, ref);
    if (id && model) loaded(id, model);
    return model;
}

template <class Verify>
bool Compatible(Verify verify) {
    return verify(kAttach, attachBytes, sizeof(attachBytes)) &&
           verify(kLoad, loadBytes, sizeof(loadBytes)) &&
           verify(kClone, cloneBytes, sizeof(cloneBytes));
}
}  // namespace obng::bench::scopes
