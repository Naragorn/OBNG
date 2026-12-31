// Included inside rhi::vk in the private profiling build.
void SceneTransition(VulkanDevice& device, unsigned tag);

static void SceneDraw(VulkanDevice& device, unsigned tag) {
    if (!device.m_bProfGpu) return;
    static thread_local unsigned last = ~0u;
    if (tag == last) return;
    last = tag;
    auto* owner = &device;
    device.Emit([owner, tag]() { SceneTransition(*owner, tag); });
}
