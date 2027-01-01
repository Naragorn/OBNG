#include "ClearReplay.inc"

static unsigned clearTarget(const VulkanDevice::ApiState& a) {
    if (!a.rt[0] || !a.ps || a.vp.X || a.vp.Y || a.vp.Width<1280 ||
        a.rs[D3DRS_ZENABLE] || a.rs[D3DRS_STENCILENABLE] || a.rs[D3DRS_ALPHABLENDENABLE]) return 0;
    const auto& module=static_cast<VkPixelShaderObj*>(a.ps)->m_kModule;
    if (module.state.load()!=ShaderModule::kReady) return 0;
    switch (module.hash) {
        case 0x343eaa21eabcdff0ull: return 1; // HDR composite
        case 0xba1ee744d329859cull: return 2; // Bloom composite
        case 0x6b2b72b908a28c64ull: return 3; // Copy translation (several program names)
        default: return 0;
    }
}

static bool replayable(VulkanDevice& d) {
    const auto* rt=d.m_apRT[0];
    const auto* ds=d.m_pDS;
    if (d.m_bInRendering || d.m_kPendingClear.colorMask!=1 || !d.m_kActiveQueries.empty() || !rt ||
        rt->Width()!=d.m_kViewport.Width || rt->Height()!=d.m_kViewport.Height ||
        rt->m_pStorage->samples!=1 || rt->m_pStorage->img.format!=VK_FORMAT_B8G8R8A8_UNORM ||
        d.m_adwRS[D3DRS_ZENABLE] || d.m_adwRS[D3DRS_STENCILENABLE]) return false;
    for (unsigned i=1;i<kMaxRenderTargets;++i) if (d.m_apRT[i]) return false;
    return !ds || (ds->m_pStorage->samples==1 && ds->Width()>=rt->Width() && ds->Height()>=rt->Height());
}

static bool checkClear(VulkanDevice& d,D3DPRIMITIVETYPE type,INT base,Word minimum,
                       Word vertices,Word start,Word count) {
    if (type!=D3DPT_TRIANGLELIST || count!=2) return false;
    const auto slot=clearTarget(d.m_kApi);
    if (!slot) return false;
    using Clock=std::chrono::steady_clock;
    static const auto epoch=Clock::now();
    const unsigned late=Clock::now()-epoch>std::chrono::seconds(51);
    static unsigned seen[2][4]{};
    auto& done=seen[late][slot];
    if (done>=2) return false;
    ClearReplay replay{};
    bool submitted=false;
    const auto draw=[&] {
        activeReplay=&replay;
        if (FAILED(d.W_DrawIndexedPrimitive(type,base,minimum,vertices,start,count))) std::abort();
        activeReplay=nullptr;
    };
    d.SyncExec([&] {
        if (!replayable(d)) return;
        submitted=true;
        draw();
    });
    if (!replay.image) return submitted;
    Snapshot colour,depth;
    colour.target=d.m_kApi.rt[0];
    depth.target=d.m_kApi.ds;
    const auto ref=colour.read(d,false,0x55);
    std::vector<Byte> z;
    if (depth.target) z=depth.read(d,false,0x22);
    d.SyncExec([&] {
        d.EndRendering();
        if (d.m_kPendingClear.colorMask || d.m_kPendingClear.depth || d.m_kPendingClear.stencil) std::abort();
        d.Transition(d.MainCmd(),*replay.image,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
        d.m_kPendingClear=replay.pending;
        replay.test=true;
        draw();
        if (!replay.folded) std::abort();
    });
    const auto diff=differences(ref,colour.read(d,false,0xaa));
    const auto dz=depth.target ? differences(z,depth.read(d,false,0xdd)) : size_t{0};
    std::fprintf(stderr,"ClearProof slot=%u late=%u size=%ux%u bytes=%zu zbytes=%zu colour=%zu depth=%zu\n",
                 slot,late,d.m_kApi.vp.Width,d.m_kApi.vp.Height,ref.size(),z.size(),diff,dz);
    ++done;
    return true;
}
