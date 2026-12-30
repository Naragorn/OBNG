#pragma once
#include "engine/scene/AttachWorldLogic.h"
#include "engine/scene/SceneUpdate.h"

namespace obng::engine::scene::attach_world::native {
namespace su = scene_update;
namespace eng = su::engine;
namespace aw = obng::engine::scene::attach_world;
using aw::Handle;
using aw::Transform;
using aw::Word;

struct Port : eng::Tree, eng::Port {
    bool Collision(Handle h) const { return eng::Dword(h, eng::kCollisionObjectOffset) != 0; }

    void NativeWorld(Handle h) const {
        reinterpret_cast<eng::NoArgFn>(eng::Slot(h, eng::kSlotUpdateWorldData))(eng::Pointer(h));
    }

    Transform ReadWorld(Handle h) const { return eng::TransformAt(h, eng::kWorldTransformOffset); }

    bool ComposeWorld(Handle h, Transform& out) const {
        const auto parent = eng::Dword(h, eng::kParentOffset);
        const Transform local = Local(h);
        if (!parent) {
            out = local;
            return true;
        }
        const Transform by = ReadWorld(parent);
        if (!aw::Safe(by) || !aw::Safe(local)) return false;
        std::uint16_t control{};
#if defined(_MSC_VER) && !defined(__clang__)
        __asm fnstcw control
#else
        asm volatile("fnstcw %0" : "=m"(control));
#endif
        const auto saved = _mm_getcsr();
        if (!aw::Supported(control, saved)) return false;
        const auto mode = aw::Rounding(control, saved);
        if (saved != mode) _mm_setcsr(mode);
        su::Compose(by, local, out);
        _mm_setcsr(saved);
        return true;
    }
};
}  // namespace obng::engine::scene::attach_world::native
