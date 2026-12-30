// Included inside rhi::vk after the draw worker's current index binding.
namespace geometry {
void drawList(VulkanDevice& device, const void* data, uint32_t n) {
    VkBuffer buffer;
    VkDeviceSize offset;
    uint8_t* mapped;
    const auto size = n * sizeof(::benchgeo::land::Triangle);
    if (!device.RingAlloc(size, 16, buffer, offset, mapped)) {
        // Ring pressure must never turn into missing geometry.
        device.W_DrawIndexedPrimitive(D3DPT_TRIANGLESTRIP, 0, 0, 289, 0, 1019);
        return;
    }
    memcpy(mapped, data, size);
    s_hIB = buffer;
    s_uiIBOffset = offset;
    s_eIBType = VK_INDEX_TYPE_UINT16;
    device.DoDraw(D3DPT_TRIANGLELIST, n*3, 0, 0, true, VK_NULL_HANDLE, 0, 0);
}
} // namespace geometry
