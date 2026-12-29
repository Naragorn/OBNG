#pragma once

#include "engine/diagnostics/PublishedWords.h"
#include <cstdint>

namespace obng::engine::world {
struct CellPlace {
    std::uint32_t world;
    std::int32_t x, y;
    bool operator==(const CellPlace&) const = default;
};
static_assert(sizeof(CellPlace) == 12);

// Readers on other threads count lookups only. The thread performing
// evictions keeps its own authoritative list for unload decisions.
template<std::uint32_t Capacity>
class CellPlaces {
    struct View {
        std::uint32_t count;
        CellPlace places[Capacity];
    };
    static_assert(sizeof(View) == 4 + 12 * Capacity);
    diagnostics::PublishedWords<View> published_;

public:
    bool Available() const { return published_.Available(); }

    template<class Slots>
    void Update(bool busy, std::uint32_t count, const Slots& slots) {
        if (busy || !count || count > Capacity) return published_.Clear();
        View view{count, {}};
        for (std::uint32_t i = 0; i < count; ++i)
            view.places[i] = {slots[i].world, slots[i].x, slots[i].y};
        published_.Publish(view);
    }

    bool Match(CellPlace place) const {
        View view;
        if (!published_.Read(view)) return false;
        for (std::uint32_t i = 0; i < view.count; ++i)
            if (view.places[i] == place) return true;
        return false;
    }
};
}  // namespace obng::engine::world
