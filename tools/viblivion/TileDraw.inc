// Private diagnostic. Keep each sample's complete primitive order. Restore
// the worker's dynamic state before any later command can use its cache.
namespace tiles {
struct Record {
    uint64_t signature{}, elements{};
    uint32_t draws{}, eligible{}, split{}, extra{};
};
static_assert(sizeof(Record)==32);
struct Trace {
    static constexpr unsigned limit = 32768;
    Record rows[limit]{};
    unsigned last{};
    ~Trace() {
        if (!last) return;
        auto* file = std::fopen("tiles.bin","wbx");
        if (!file || std::fwrite(rows,sizeof(Record),last,file) != last || std::fclose(file)) std::abort();
    }
    void add(uint64_t frame, uint64_t hash, unsigned vertices, bool eligible, unsigned n, unsigned state) {
        if (!frame || frame > limit) std::abort();
        auto& row = rows[frame-1];
        constexpr uint64_t prime = 1099511628211ULL;
        row.signature = ((row.signature ^ hash)*prime ^ ((uint64_t(state)<<32)|vertices))*prime;
        row.elements += vertices;
        ++row.draws;
        row.eligible += eligible;
        row.split += n != 0;
        row.extra += n ? n-1 : 0;
        last = unsigned(frame);
    }
};

struct Totals {
    uint64_t split{}, extra{};
    ~Totals() {
        fprintf(stderr, "TileSummary split=%llu extra=%llu\n",
                static_cast<unsigned long long>(split),static_cast<unsigned long long>(extra));
    }
};

static unsigned issue(VulkanDevice& d, unsigned edge, unsigned count, unsigned first, int base) {
    const auto& sc = d.m_kDyn.sc;
    auto cmd = d.Frame().main;
    auto n = ::grasstile::divide(sc.extent.width,sc.extent.height,edge,[&](unsigned x,unsigned y,unsigned w,unsigned h) {
        const VkRect2D rect{{int32_t(x),int32_t(y)},{w,h}};
        vkCmdSetScissor(cmd,0,1,&rect);
        vkCmdDrawIndexed(cmd,count,1,first,base,0);
    });
    if (n) {
        static Totals totals;
        ++totals.split;
        totals.extra += n-1;
        vkCmdSetScissor(cmd,0,1,&sc);
        d.m_uiDrawCount += n-1;
        d.m_uiFrameDraws += n-1;
        d.m_kProf.draws += n-1;
        d.m_kProf.verts += (n-1)*count;
    }
    return n;
}

static bool dispatch(VulkanDevice& d, const ShaderModule& shader, const PipelineKey& key,
                     bool indexed, unsigned count, unsigned first, int base, unsigned edge) {
    const auto frame = d.m_uiPresents+1;
    const auto& s = d.m_adwRS;
    const auto& dyn = d.m_kDyn;
    const bool eligible = indexed && key.samples <= 1 && shader.bench == ::benchgeo::Shader::GrassPS &&
        d.m_pVS && d.m_pVS->m_kModule.bench == ::benchgeo::Shader::GrassVS &&
        !first && !base && !d.m_apRT[1] && d.m_kActiveQueries.empty() &&
        d.m_bDynValid && dyn.depthWrite && dyn.depthTest && !dyn.stencilTest &&
        !dyn.sc.offset.x && !dyn.sc.offset.y && s[D3DRS_ALPHABLENDENABLE] &&
        s[D3DRS_ALPHATESTENABLE] && s[D3DRS_ALPHAFUNC] == D3DCMP_GREATER &&
        ::grasstile::nearby(d.m_afVSConstF,count);
    const bool ref = ::benchalpha::generic() || ::shaderpair::reference(frame, ::vegetation::phase());
    const unsigned n = eligible && !ref ? issue(d,edge,count,first,base) : 0;
    if (::vegetation::proof()) {
        static thread_local bool pending{};
        if (ref || pending) {
            fprintf(stderr, "TileBind reference=%u eligible=%u draws=%u\n", unsigned(ref), unsigned(eligible), n ? n : 1);
            pending = ref;
        }
    }
    if (d.m_bProfGpu && d.m_iCategory == 2 && ActivePairPass() == 406) {
        static Trace trace;
        const auto state = ::shaderpair::state(s[D3DRS_ALPHABLENDENABLE], s[D3DRS_ALPHATESTENABLE],
                s[D3DRS_ALPHAFUNC], s[D3DRS_ALPHAREF], s[D3DRS_FOGENABLE], s[D3DRS_FOGTABLEMODE], indexed);
        trace.add(frame,shader.hash,count,eligible,n,state);
    }
    return n != 0;
}
} // namespace tiles
