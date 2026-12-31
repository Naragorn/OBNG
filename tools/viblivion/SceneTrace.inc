// Included inside rhi::vk, in VkProfile.cpp. This harness uses one device.
// One row per adjacent timestamp interval within the scene. The native
// profiler already handles query availability, serials and submissions.
namespace {
struct SceneInterval {
    uint64_t frame;
    double ms;
    uint32_t tag;
    uint32_t reserved;
};
static_assert(sizeof(SceneInterval) == 24);
struct SceneTrace {
    static constexpr uint32_t capacity = 4u << 20;
    SceneInterval* output{};
    uint16_t tags[kFrames][VulkanDevice::kProfQueries]{};
    unsigned active{};

    void open() {
        const auto size = capacity * sizeof(SceneInterval);
        const int fd = ::open("scene.bin", O_RDWR | O_CREAT | O_EXCL, 0600);
        if (fd < 0 || ftruncate(fd, size)) std::abort();
        auto* mem = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        close(fd);
        if (mem == MAP_FAILED) std::abort();
        output = static_cast<SceneInterval*>(mem);
    }

    void mark(unsigned slot, unsigned index) {
        if (index >= VulkanDevice::kProfQueries) {
            output[0].reserved = 1;
            return;
        }
        tags[slot][index] = static_cast<uint16_t>(active);
    }

    void record(unsigned slot, unsigned index, uint64_t frame, double ms) {
        const auto next = output[0].frame + 1;
        if (next >= capacity) std::abort();
        output[next] = {frame, ms, tags[slot][index], 0};
        output[0].frame = next;
    }
};
static SceneTrace sceneTrace;
} // namespace

void SceneTransition(VulkanDevice& device, unsigned tag) {
    if (sceneTrace.active == tag) return;
    sceneTrace.active = tag;
    // Do not call EndRendering or change attachments for a timestamp.
    if (device.m_iCategory == 2) device.ProfMark(2);
}
