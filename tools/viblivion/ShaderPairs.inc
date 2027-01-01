// Called only for a paired diagnostic. The worker's current pass follows
// queued scene markers. The counter at DoDraw names the previous Present.
unsigned ActivePairPass();
namespace {
struct PairTrace {
    static constexpr unsigned capacity = 32768;
    ::shaderpair::Work work[capacity][2]{};
    unsigned last{};

    ~PairTrace() {
        if (!last) return;
        auto* file = std::fopen("shader-pairs.bin", "wbx");
        if (!file || std::fwrite(work, sizeof(work[0]), last, file) != last ||
            std::fclose(file)) std::abort();
    }

    void record(VulkanDevice& d, const ShaderModule& shader, const PipelineKey& key,
                uint32_t count, bool indexed) {
        const auto frame = d.m_uiPresents+1;
        const auto pass = ActivePairPass();
        if (d.m_iCategory != 2 || (pass != 15 && pass != 406)) return;
        if (frame == 0 || frame > capacity || (key.ps != shader.benchOriginal && key.ps != shader.module))
            std::abort();
        const auto& s = d.m_adwRS;
        const auto state = ::shaderpair::state(s[D3DRS_ALPHABLENDENABLE], s[D3DRS_ALPHATESTENABLE],
                s[D3DRS_ALPHAFUNC], s[D3DRS_ALPHAREF], s[D3DRS_FOGENABLE], s[D3DRS_FOGTABLEMODE], indexed);
        const bool original = shader.benchWave ? !::wave::active(key.alphaTest) : key.ps == shader.benchOriginal;
        work[frame-1][pass == 15].append(shader.hash, count, state,
                                       original, key.alphaTest >= 16);
        last = static_cast<unsigned>(frame);
    }
};
} // namespace

namespace coverage {
bool measure(VulkanDevice&, uint64_t, const PipelineKey&, bool, uint32_t, uint32_t, int32_t);
}

static inline bool recordDraw(VulkanDevice& d, const ShaderModule& shader, const PipelineKey& key,
                              bool indexed, uint32_t count, uint32_t first, int32_t base) {
    d.m_kProf.verts += count;
    if (!d.m_bProfGpu) return false;
    if ((shader.benchOriginal || shader.benchWave) && ::vegetation::phase()) {
        static PairTrace pairTrace;
        pairTrace.record(d, shader, key, count, indexed);
    }
    if (::vegetation::coverage()) return coverage::measure(d, shader.hash, key, indexed, count, first, base);
    return ::vegetation::probe() && fragment::measure(d, indexed, count, first, base);
}
