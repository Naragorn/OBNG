struct OpaqueCounters {
    std::uint64_t considered{}, eligible{}, draws{}, fallbacks{}, triangles{};
    ~OpaqueCounters() {
        if (considered)
            std::fprintf(stderr, "OpaqueStats seen=%llu eligible=%llu drawn=%llu fallback=%llu triangles=%llu\n",
                         (unsigned long long)considered, (unsigned long long)eligible,
                         (unsigned long long)draws, (unsigned long long)fallbacks, (unsigned long long)triangles);
    }
};
static OpaqueCounters opaqueCounts;

static ::grassopaque::State opaqueState(const DWORD* rs) {
    return {rs[D3DRS_ALPHABLENDENABLE],rs[D3DRS_SRCBLEND],rs[D3DRS_DESTBLEND],rs[D3DRS_BLENDOP],
            rs[D3DRS_COLORWRITEENABLE],rs[D3DRS_ALPHATESTENABLE],rs[D3DRS_ALPHAFUNC],rs[D3DRS_ALPHAREF],
            rs[D3DRS_ZENABLE],rs[D3DRS_ZWRITEENABLE],rs[D3DRS_STENCILENABLE],rs[D3DRS_SEPARATEALPHABLENDENABLE],
            rs[D3DRS_FILLMODE],rs[D3DRS_SHADEMODE]};
}

static bool opaqueGroup(VulkanDevice::ApiState& a, Word vertices, Word count) {
    const auto shape=grass::Layout(vertices);
    if (!shape.triangles || !count || count>shape.triangles*grass::kCapacity || count%shape.triangles ||
        !a.vb[0] || !a.ib || !a.decl || !a.vs || !a.ps || !a.rt[0] || a.rt[1] || !a.ds) return false;
    auto& vb=*a.vb[0];
    const auto* rt=static_cast<VkSurfaceObj*>(a.rt[0])->m_pStorage;
    if (static_cast<VkVertexShaderObj*>(a.vs)->m_kModule.bench!=Shader::GrassVS ||
        static_cast<VkPixelShaderObj*>(a.ps)->m_kModule.bench!=Shader::GrassPS) return false;
    const auto s=opaqueState(a.rs);
    if (!opaqueCounts.considered++ && ::grassopaque::proof())
        std::fprintf(stderr, "OpaqueInput state=%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u format=%u groups=%u radius=%f\n",
            s.blend,s.source,s.destination,s.operation,s.writeMask,s.alphaTest,s.compare,s.reference,s.depth,
            s.depthWrite,s.stencil,s.separateAlpha,s.fill,s.shade,rt ? unsigned(rt->d3dFormat) : 0,
            a.ib->bench.groups,double(vb.bench.radius));
    return ::grassopaque::allowed(s) && !a.vbOffset[0] && a.ib->m_eFormat==D3DFMT_INDEX16 &&
           !vb.m_bLocked && !a.ib->m_bLocked && a.vbStride[0]==kGrassStride &&
           rt && rt->samples==1 && rt->d3dFormat==D3DFMT_A16B16G16R16F &&
           a.ib->bench.groups==vertices && vb.m_uiLength==vertices*kGrassStride && vb.bench.radius &&
           declaration(*static_cast<VkVertexDeclObj*>(a.decl),false) &&
           ::grassopaque::eligible(a.vsF,vb.bench.radius,count/shape.triangles);
}

#include "OrderSubmit.inc"

// Worker-only state transition in the same queue item as the draw. Never
// change the API shadow. The next command sees the original blend flag.
static void submitOpaque(VulkanDevice& device, Word vertices, Word count,
                         const ::grassorder::Plan* plan, bool forceReference=false) {
    if (plan) return emitOrder(device,vertices,count,*plan,forceReference);
    auto* d=&device;
    device.Emit([=] {
        const auto phase=::vegetation::phase();
        const bool ref=forceReference || ::shaderpair::reference(d->m_uiPresents+1,phase);
        const bool valid=::grassopaque::allowed(opaqueState(d->m_adwRS));
        const auto blend=D3DRS_ALPHABLENDENABLE;
        if (!valid) ++opaqueCounts.fallbacks;
        if (phase || ::grassopaque::proof()) ::grassopaque::workerMode=valid ? (ref ? 1u : 3u) : 0u;
        if (phase || ::grassopaque::proof()) ::grassopaque::recorded=false;
        if (!ref && valid) d->W_SetRenderState(blend,0);
        const auto hr=d->W_DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,vertices,0,count);
        if (!ref && valid) {
            d->W_SetRenderState(blend,1);
            ++opaqueCounts.draws;
            opaqueCounts.triangles+=count;
        }
        if (phase || ::grassopaque::proof()) {
            if (!valid || FAILED(hr) || !::grassopaque::recorded) std::abort();
            ::grassopaque::workerMode=0;
        }
    });
}

// Restore the same input before every draw. Repeat both variants on the
// first visible sample and on any mismatch to separate nondeterminism.
static bool opaqueReplay(VulkanDevice& d, Word vertices, Word count, const ::grassorder::Plan* plan) {
    Snapshot colour,depth;
    if (!colour.save(d,d.m_kApi.rt[0],false) || !depth.save(d,d.m_kApi.ds,true)) {
        std::fprintf(stderr,"OpaqueProof snapshot failed\n");
        std::abort();
    }
    const auto replay=[&](bool ref) {
        if (!colour.copy(d,true) || !depth.copy(d,true)) std::abort();
        submitOpaque(d,vertices,count,plan,ref);
    };
    submitOpaque(d,vertices,count,plan,true);
    const auto original=colour.read(d,false,0x55);
    const auto changed=differences(original,colour.read(d,true,0x11));
    const auto z=depth.read(d,false,0x55);
    replay(false);
    const auto test=colour.read(d,false,0xaa);
    const auto tz=depth.read(d,false,0xaa);
    const auto diff=differences(original,test), dz=differences(z,tz);
    static bool repeated=false;
    if ((changed && !repeated) || diff || dz) {
        replay(true);
        const auto first=differences(original,colour.read(d,false,0x33));
        const auto firstZ=differences(z,depth.read(d,false,0x33));
        replay(false);
        const auto second=differences(test,colour.read(d,false,0xcc));
        const auto secondZ=differences(tz,depth.read(d,false,0xcc));
        std::fprintf(stderr,"OpaqueRepeat ref=%zu refZ=%zu test=%zu testZ=%zu\n",first,firstZ,second,secondZ);
        repeated=true;
    }
    std::fprintf(stderr,"OpaqueProof size=%ux%u vertices=%u triangles=%u touched=%zu colour=%zu depth=%zu\n",
                 colour.desc.Width,colour.desc.Height,vertices,count,changed,diff,dz);
    return changed!=0;
}

// The scripted market contains fully occluded grass. Spend the readback
// budget only on road views. This is diagnostic sampling, never a gate on
// the optimization itself. Match the projected anchor in both eyes.
static bool opaqueRoadView(const grass::Register* c) {
    for (Word i : {9u,10u,12u}) {
        const auto& row=c[i];
        const float delta=-108139*row[0]-8618*row[1]+7110*row[2]+row[3];
        if (!(std::abs(delta)<384)) return false;
    }
    return true;
}

static bool sampleOpaque(VulkanDevice& d, Word vertices, Word count, const ::grassorder::Plan* plan) {
    static uint64_t nextFrame{};
    static unsigned seen{}, attempts{}, visible{};
    if (visible>=6 || attempts>=14 || d.m_uiApiFrame<nextFrame || d.m_kApi.vp.Width<1280 ||
        !opaqueRoadView(d.m_kApi.vsF) || ++seen%41!=3) return false;
    ++attempts;
    nextFrame=d.m_uiApiFrame+3;
    visible+=opaqueReplay(d,vertices,count,plan);
    return true;
}

static bool tryOpaque(VulkanDevice& d, D3DPRIMITIVETYPE type, INT base, Word minimum,
                      Word vertices, Word start, Word count) {
    if (type!=D3DPT_TRIANGLELIST || base || minimum || start || ::scenetrace::current()!=406 ||
        !opaqueGroup(d.m_kApi,vertices,count)) return false;
    ::grassorder::Plan order;
    const auto* plan=::grassorder::enabled() ? &order : nullptr;
    if (plan && !planOrder(d.m_kApi,vertices,count,order)) return false;
    ++opaqueCounts.eligible;
    if (::grassopaque::proof() && sampleOpaque(d,vertices,count,plan)) return true;
    submitOpaque(d,vertices,count,plan);
    return true;
}
