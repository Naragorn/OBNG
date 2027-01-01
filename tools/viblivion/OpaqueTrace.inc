// Count actual worker submissions, including unmodified grass, in the
// existing scene interval. No writes or timers in an ordinary run.
namespace {
struct OpaqueTrace {
    static constexpr unsigned capacity=32768;
    ::shaderpair::Work work[capacity][2]{};
    unsigned last{};
    ~OpaqueTrace() {
        if (!last) return;
        auto* out=std::fopen("opaque.bin","wbx");
        if (!out || std::fwrite(work,sizeof(work[0]),last,out)!=last || std::fclose(out)) std::abort();
    }

    void track(VulkanDevice& d, const ShaderModule& shader, const PipelineKey& key, uint32_t count,
               bool indexed, unsigned mode) {
        const auto frame=d.m_uiPresents+1;
        if (!frame || frame>capacity) std::abort();
        const auto& s=d.m_adwRS;
        const bool ref=::shaderpair::reference(frame,::vegetation::phase());
        const auto flags=::shaderpair::state(mode || s[D3DRS_ALPHABLENDENABLE],s[D3DRS_ALPHATESTENABLE],
                s[D3DRS_ALPHAFUNC],s[D3DRS_ALPHAREF],s[D3DRS_FOGENABLE],s[D3DRS_FOGTABLEMODE],indexed);
        // Keep the original blend bit in the shape hash. Record the actual
        // pipeline separately and include the eligibility sequence.
        auto* row=work[frame-1];
        row[0].append(shader.hash,count,flags | (unsigned(mode!=0)<<24),ref,false);
        if (mode) {
            const bool ordered=::grassorder::enabled();
            const bool original=ordered ? mode==1 : bool(key.blendEnable);
            row[1].append(shader.hash^::grassorder::stamp,count,flags,original,!original);
        }
        last=unsigned(frame);
    }
};
} // namespace

static void checkOpaque(VulkanDevice& d, const ShaderModule& shader, const PipelineKey& key,
                        uint32_t count, bool indexed) {
    const auto mode=::grassopaque::workerMode;
    if (mode) {
        if (shader.bench!=::benchgeo::Shader::GrassPS || !indexed || key.blendEnable!=(::grassorder::enabled() || mode==1) ||
            ::grassopaque::recorded) std::abort();
        ::grassopaque::recorded=true;
    }
    if (!d.m_bProfGpu || !::vegetation::phase()) return;
    if (d.m_iCategory!=2 || ActivePairPass()!=406) {
        if (mode) std::abort();
        return;
    }
    static OpaqueTrace trace;
    trace.track(d,shader,key,count,indexed,mode);
}
