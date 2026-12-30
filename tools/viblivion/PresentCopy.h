#pragma once

#include <vulkan/vulkan.h>

namespace paired {

// Only the final transfer path. Gamma correction and all other render work
// have finished before this point. Never replace a filter or a format conversion.
inline bool exactCopy(VkFormat src, VkFormat dst, const VkImageBlit& b, VkFilter filter) {
    if (src != VK_FORMAT_B8G8R8A8_UNORM || src != dst || filter != VK_FILTER_NEAREST) return false;
    const auto& a = b.srcOffsets;
    const auto& z = b.dstOffsets;
    return a[0].x == 0 && a[0].y == 0 && a[0].z == 0 &&
           z[0].x == 0 && z[0].y == 0 && z[0].z == 0 &&
           a[1].x > 0 && a[1].y > 0 && a[1].z == 1 &&
           z[1].x == a[1].x && z[1].y == a[1].y && z[1].z == 1;
}

inline bool transfer(VkCommandBuffer cmd, VkImage src, VkImage dst, const VkImageBlit& b,
                     VkFormat from, VkFormat to, VkFilter filter, bool enabled) {
    constexpr auto read = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    constexpr auto write = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    if (enabled && exactCopy(from, to, b, filter)) {
        const VkExtent3D size{static_cast<uint32_t>(b.srcOffsets[1].x), static_cast<uint32_t>(b.srcOffsets[1].y), 1};
        const VkImageCopy copy{b.srcSubresource, b.srcOffsets[0], b.dstSubresource, b.dstOffsets[0], size};
        vkCmdCopyImage(cmd, src, read, dst, write, 1, &copy);
        return true;
    }
    vkCmdBlitImage(cmd, src, read, dst, write, 1, &b, filter);
    return false;
}

} // namespace paired
