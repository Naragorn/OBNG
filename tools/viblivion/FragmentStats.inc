// Included in the private VkProfile.cpp after SceneTrace.inc.
namespace fragment {
constexpr unsigned limit = 4096;
constexpr uint64_t capacity = 4ull << 20;
struct Row {
    uint64_t frame, primitives, fragments;
    uint32_t pass, state, sample, mode;
};
static_assert(sizeof(Row) == 40);

struct Queries {
    struct Slot {
        VkQueryPool pool{};
        unsigned used{};
        Row rows[limit]{};
    } slots[kFrames];
    struct Result { uint64_t primitives, fragments; } result[limit];
    Row* out{};

    void open(VkDevice device) {
        const auto size = capacity * sizeof(Row);
        const int fd = ::open("fragments.bin", O_RDWR | O_CREAT | O_EXCL, 0600);
        if (fd < 0 || ftruncate(fd, size)) std::abort();
        auto* p = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
        close(fd);
        if (p == MAP_FAILED) std::abort();
        out = static_cast<Row*>(p);
        VkQueryPoolCreateInfo info{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        info.queryType = VK_QUERY_TYPE_PIPELINE_STATISTICS;
        info.queryCount = limit;
        info.pipelineStatistics = VK_QUERY_PIPELINE_STATISTIC_INPUT_ASSEMBLY_PRIMITIVES_BIT |
                                  VK_QUERY_PIPELINE_STATISTIC_FRAGMENT_SHADER_INVOCATIONS_BIT;
        for (auto& s : slots)
            if (vkCreateQueryPool(device, &info, nullptr, &s.pool) != VK_SUCCESS) std::abort();
    }

    void reset(unsigned index, VkCommandBuffer cmd) {
        auto& s = slots[index];
        if (s.used) std::abort();
        vkCmdResetQueryPool(cmd, s.pool, 0, limit);
    }

    void done(VkDevice device, unsigned index, uint64_t frame) {
        auto& s = slots[index];
        if (!s.used) return;
        auto& n = out->frame;
        if (n+s.used >= capacity) std::abort();
        if (vkGetQueryPoolResults(device, s.pool, 0, s.used, sizeof(result), result, sizeof(Result),
                                  VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) std::abort();
        for (unsigned i = 0; i < s.used; ++i) {
            Row row = s.rows[i];
            row.frame = frame;
            row.primitives = result[i].primitives;
            row.fragments = result[i].fragments;
            out[++n] = row;
        }
        s.used = 0;
    }

    void shutdown(VkDevice device) {
        if (!out) return;
        for (auto& s : slots) vkDestroyQueryPool(device, s.pool, nullptr);
        munmap(out, capacity*sizeof(Row));
        out = nullptr;
    }
};
static Queries queries;

static bool target(VulkanDevice& d) {
    return d.m_iCategory == 2 && (sceneTrace.active == 15 || sceneTrace.active == 406);
}

bool eligible(VulkanDevice& d, unsigned tag) {
    return target(d) && sceneTrace.active == tag && d.m_kActiveQueries.empty();
}

static unsigned state(const VulkanDevice& d) {
    const auto& rs = d.m_adwRS;
    const auto& dyn = d.m_kDyn;
    return unsigned(dyn.depthTest) | (unsigned(dyn.depthWrite)<<1) |
           (unsigned(bool(rs[D3DRS_ALPHATESTENABLE]))<<2) |
           (unsigned(bool(rs[D3DRS_ALPHABLENDENABLE]))<<3) |
           (unsigned(dyn.depthOp)<<4) | (unsigned(dyn.stencilTest)<<7) |
           ((rs[D3DRS_ALPHAFUNC]&15u)<<8) | ((rs[D3DRS_ALPHAREF]&255u)<<12);
}

static void countDraw(VulkanDevice& d, bool indexed, uint32_t count, uint32_t start, int32_t base,
                      unsigned mode) {
    auto& s = queries.slots[d.m_uiFrame];
    if (s.used == limit) std::abort();
    const auto index = s.used++;
    s.rows[index] = {0, 0, 0, sceneTrace.active-1, state(d), replay().id, mode};
    const auto cmd = d.Frame().main;
    vkCmdBeginQuery(cmd, s.pool, index, 0);
    if (indexed) vkCmdDrawIndexed(cmd, count, 1, start, base, 0);
    else vkCmdDraw(cmd, count, 1, start, 0);
    vkCmdEndQuery(cmd, s.pool, index);
}

bool measure(VulkanDevice& d, bool indexed, uint32_t count, uint32_t start, int32_t base) {
    if (!target(d)) return false;
    const auto r = replay();
    if (r.id) {
        if (!d.m_kDyn.depthTest || d.m_kDyn.stencilTest || !d.m_kActiveQueries.empty()) std::abort();
        const auto cmd = d.Frame().main;
        if (r.mode == 1) {
            vkCmdSetDepthCompareOp(cmd, VK_COMPARE_OP_ALWAYS);
            countDraw(d, indexed, count, start, base, 1);
            vkCmdSetDepthCompareOp(cmd, d.m_kDyn.depthOp);
            return true;
        }
        vkCmdSetDepthCompareOp(cmd, VK_COMPARE_OP_NEVER);
        countDraw(d, indexed, count, start, base, 2);
        vkCmdSetDepthCompareOp(cmd, d.m_kDyn.depthOp);
    }
    countDraw(d, indexed, count, start, base, 0);
    return true;
}
} // namespace fragment
