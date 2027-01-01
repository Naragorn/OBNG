// Separate diagnostic only. Paired coverage and invocation counts for the
// restored live depth test, with and without the shader's final alpha test.
namespace coverage {
constexpr unsigned limit = 64;
constexpr unsigned capacity = 32768;
struct Row {
    uint64_t frame, shader, passed, invocations;
    uint32_t tag, serial, mode, state, count, first;
    int32_t base;
    uint32_t key;
};
static_assert(sizeof(Row) == 64);

struct Slot {
    VkQueryPool occlusion{}, stats{};
    Row local[limit]{};
    unsigned used{};
};

struct Queries {
    Slot slots[kFrames]{};
    Row* out{};
    unsigned written{};

    void open(VulkanDevice& d) {
        if (!d.m_bPreciseOcclusion || ::vegetation::probe() || ::vegetation::phase()) std::abort();
        const int fd = ::open("coverage.bin", O_RDWR | O_CREAT | O_EXCL, 0600);
        const auto size = sizeof(Row)*capacity;
        if (fd < 0 || ftruncate(fd, size)) std::abort();
        auto* mem = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        close(fd);
        if (mem == MAP_FAILED) std::abort();
        out = static_cast<Row*>(mem);
        for (auto& s : slots) {
            VkQueryPoolCreateInfo info{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            info.queryType = VK_QUERY_TYPE_OCCLUSION;
            info.queryCount = limit;
            if (vkCreateQueryPool(d.m_hDevice, &info, nullptr, &s.occlusion) != VK_SUCCESS) std::abort();
            info.queryType = VK_QUERY_TYPE_PIPELINE_STATISTICS;
            info.pipelineStatistics = VK_QUERY_PIPELINE_STATISTIC_FRAGMENT_SHADER_INVOCATIONS_BIT;
            if (vkCreateQueryPool(d.m_hDevice, &info, nullptr, &s.stats) != VK_SUCCESS) std::abort();
        }
    }

    void reset(unsigned index, VkCommandBuffer cmd) {
        auto& s = slots[index];
        if (s.used) std::abort();
        vkCmdResetQueryPool(cmd, s.occlusion, 0, limit);
        vkCmdResetQueryPool(cmd, s.stats, 0, limit);
    }

    void done(VkDevice device, unsigned index, uint64_t frame) {
        auto& s = slots[index];
        if (!s.used) return;
        if (written+s.used >= capacity) std::abort();
        uint64_t samples[limit], invocations[limit];
        if (vkGetQueryPoolResults(device, s.occlusion, 0, s.used, sizeof(samples), samples,
                                  sizeof(uint64_t), VK_QUERY_RESULT_64_BIT) != VK_SUCCESS ||
            vkGetQueryPoolResults(device, s.stats, 0, s.used, sizeof(invocations), invocations,
                                  sizeof(uint64_t), VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) std::abort();
        for (unsigned i=0; i<s.used; ++i) {
            Row row = s.local[i];
            row.frame = frame;
            row.passed = samples[i];
            row.invocations = invocations[i];
            out[++written] = row;
        }
        out[0].frame = written;
        s.used = 0;
    }

    void shutdown(VkDevice device) {
        if (!out) return;
        for (auto& s : slots) {
            vkDestroyQueryPool(device, s.occlusion, nullptr);
            vkDestroyQueryPool(device, s.stats, nullptr);
        }
        munmap(out, capacity*sizeof(Row));
        out = nullptr;
    }
};
static Queries queries;

static void issue(VulkanDevice& d, Row row) {
    auto& s = queries.slots[d.m_uiFrame];
    if (s.used == limit) std::abort();
    const auto index = s.used++;
    s.local[index] = row;
    const auto cmd = d.Frame().main;
    vkCmdBeginQuery(cmd, s.occlusion, index, VK_QUERY_CONTROL_PRECISE_BIT);
    vkCmdBeginQuery(cmd, s.stats, index, 0);
    vkCmdDrawIndexed(cmd, row.count, 1, row.first, row.base, 0);
    vkCmdEndQuery(cmd, s.stats, index);
    vkCmdEndQuery(cmd, s.occlusion, index);
}

bool measure(VulkanDevice& d, uint64_t shader, const PipelineKey& key, bool indexed,
             uint32_t count, uint32_t first, int32_t base) {
    const auto r = fragment::replay();
    if (!r.id) return false;
    if (!indexed || !fragment::eligible(d, sceneTrace.active) || !d.m_kDyn.depthTest ||
        d.m_kDyn.stencilTest || key.samples > 1 || key.alphaTest != (r.mode ? 0u : 1u)) std::abort();
    Row row{0, shader, 0, 0, sceneTrace.active-1, r.id, r.mode, fragment::state(d), count, first, base, key.alphaTest};
    if (!r.mode) {
        vkCmdSetDepthCompareOp(d.Frame().main, VK_COMPARE_OP_NEVER);
        auto reject = row;
        reject.mode = 2;
        issue(d, reject);
        vkCmdSetDepthCompareOp(d.Frame().main, d.m_kDyn.depthOp);
    }
    issue(d, row);
    return true;
}
} // namespace coverage
