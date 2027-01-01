// Called only for a sampled layout transition in DoDraw, after the
// existing substitution of feedback reads with dummy textures.
namespace geometry {
#include "ClearReplay.inc"
}
namespace {
struct ClearRow {
    uint64_t signature{};
    uint32_t events[5]{};
    uint32_t merged{};
};
static_assert(sizeof(ClearRow)==32);

struct ClearCounts {
    static constexpr unsigned limit=32768;
    ClearRow trace[limit]{};
    unsigned last{};
    uint64_t total{},folded{},refused{};

    ~ClearCounts() {
        if (total || refused)
            std::fprintf(stderr,"ClearChecks eligible=%llu folded=%llu refused=%llu\n",
                         static_cast<unsigned long long>(total),static_cast<unsigned long long>(folded),
                         static_cast<unsigned long long>(refused));
        if (!last) return;
        auto* file=std::fopen("clear-frames.bin","wbx");
        if (!file || std::fwrite(trace,sizeof(trace[0]),last,file)!=last || std::fclose(file)) std::abort();
    }

    void mark(VulkanDevice& d,const GpuImage& img,::foldclear::State s,bool fold,unsigned phase) {
        ++total;
        folded+=fold;
        if (!phase) return;
        const auto frame=d.m_uiPresents+1;
        if (!frame || frame>limit || unsigned(d.m_iCategory)>=5 || !d.m_bProfGpu) std::abort();
        auto& row=trace[frame-1];
        const auto flags=s.colours | (unsigned(s.depth)<<8) | (unsigned(s.stencil)<<9);
        const auto value=uint64_t(img.width)<<48 | uint64_t(img.height)<<32 |
                         uint64_t(img.format)<<16 | (unsigned(d.m_iCategory)<<12) | flags;
        row.signature=(row.signature^value)*1099511628211ull;
        ++row.events[d.m_iCategory];
        row.merged+=fold;
        last=static_cast<unsigned>(frame);
    }
};
static ClearCounts clearCounts;

static bool distinctTexture(const VulkanDevice& d,const GpuImage& img) {
    auto separate=[&](const VkSurfaceObj* target) {
        if (!target) return true;
        const auto& attachment=target->m_pStorage->img;
        return ::foldclear::separate(img.image,img.alloc,attachment.image,attachment.alloc);
    };
    if (!separate(d.m_pDS)) return false;
    for (auto* rt : d.m_apRT) if (!separate(rt)) return false;
    return true;
}

static void prepareInput(VulkanDevice& d,VkCommandBuffer cmd,GpuImage& img,VkImageLayout layout,bool& held) {
    const auto& p=d.m_kPendingClear;
    bool fold=false;
    if (!d.m_bInRendering && (p.colorMask || p.depth || p.stencil) && ::foldclear::enabled()) {
        const ::foldclear::State state{p.colorMask,p.depth,p.stencil,d.m_bInRendering,!d.m_kActiveQueries.empty()};
        if (::foldclear::pending(state) && distinctTexture(d,img)) {
            const auto phase=::foldclear::phase();
            fold=::foldclear::active(d.m_uiPresents+1,phase);
            if (::foldclear::proof() && geometry::activeReplay) {
                auto& r=*geometry::activeReplay;
                if (!r.test && img.layout==VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL && !held) {
                    r.pending=p;
                    r.image=&img;
                    fold=false;
                }
                if (r.test && r.image==&img) r.folded=fold;
            }
            if (!held) clearCounts.mark(d,img,state,fold,phase);
            held=fold;
        } else {
            ++clearCounts.refused;
        }
    }
    if (!fold) d.EndRendering();
    d.Transition(cmd,img,layout);
}
} // namespace
