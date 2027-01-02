#pragma once
#include <cstdint>
#include <limits>

// Vulkan dynamic offsets are 32-bit even on the 64-bit host. Lay out a
// complete upload before reserving space. No retries across ring boundaries.
namespace stereo_uniform {
struct Group {
    uint32_t offset[4]{};
    uint32_t bytes = 0;
    bool plan(const uint64_t (&sizes)[4], uint64_t alignment) {
        if (!alignment || (alignment & (alignment-1)) || alignment > UINT32_MAX) return false;
        uint64_t end = 0;
        for (int i=0; i!=4; ++i) {
            const uint64_t at = (end+alignment-1) & ~(alignment-1);
            if (at>UINT32_MAX || sizes[i]>UINT32_MAX-at || (!sizes[i] && i<3)) return false;
            offset[i] = uint32_t(at);
            end = at + sizes[i];
        }
        bytes = uint32_t(end);
        return true;
    }
    bool fits(uint64_t start) const {
        return bytes && start <= std::numeric_limits<uint32_t>::max()-bytes;
    }
};
}
