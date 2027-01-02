#include "MvUniform.h"

namespace rhi::vk::mv {
static const uint8_t* source(VulkanDevice& d, const VulkanDevice::ConstUpload& block) {
    auto resolve = [&](const GpuBuffer& b) -> const uint8_t* {
        if (b.buffer != block.buffer || block.offset > b.size || block.range > b.size-block.offset)
            return nullptr;
        return b.mapped ? b.mapped+block.offset : nullptr;
    };
    for (const auto& frame : d.m_akFrames) {
        if (auto* ptr = resolve(frame.ring)) return ptr;
        for (const auto& buffer : frame.overflow)
            if (auto* ptr = resolve(buffer)) return ptr;
    }
    return nullptr;
}

// Rare rollover. The old sequence of small requests could select a different
// buffer for each block. Pin all source byte ranges before RingAlloc can grow
// the overflow vector. Commit new handles only after the group is complete.
static VkBuffer regroup(VulkanDevice& d) {
    VulkanDevice::ConstUpload* blocks[] = {&d.m_kVSConstUpload,&d.m_kPSConstUpload,&d.m_kRSUpload,&d.m_kFFUpload};
    const uint8_t* read[4]{};
    uint64_t lengths[4]{};
    for (int i=0; i!=4; ++i) {
        if (i==3 && !blocks[i]->buffer) break;
        lengths[i] = blocks[i]->range;
        read[i] = source(d,*blocks[i]);
        if (!read[i]) return VK_NULL_HANDLE;
    }
    const auto alignment = d.m_kProps.limits.minUniformBufferOffsetAlignment;
    stereo_uniform::Group span;
    VkBuffer result{};
    VkDeviceSize first{};
    uint8_t* dst{};
    if (!span.plan(lengths,alignment) || !d.RingAlloc(span.bytes,alignment,result,first,dst) ||
        !dst || !span.fits(first)) return VK_NULL_HANDLE;
    for (int i=0; i!=4; ++i) {
        if (lengths[i]) memcpy(dst+span.offset[i],read[i],lengths[i]);
        *blocks[i] = {result,lengths[i] ? first+span.offset[i] : 0,lengths[i] ? lengths[i] : sizeof(FFStateBlock)};
    }
    return result;
}

static VkBuffer together(VulkanDevice& d) {
    const auto vs = d.m_kVSConstUpload.buffer;
    auto& ff = d.m_kFFUpload;
    if (vs && d.m_kPSConstUpload.buffer == vs && d.m_kRSUpload.buffer == vs && (!ff.buffer || ff.buffer == vs)) {
        if (!ff.buffer) ff = {vs,0,sizeof(FFStateBlock)};
        return vs;
    }
    auto buffer = regroup(d);
    if (!buffer) Log("Vulkan: failed to place the uniform group in a single buffer");
    return buffer;
}
} // namespace rhi::vk::mv
