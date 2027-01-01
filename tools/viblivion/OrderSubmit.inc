// Included in the private geometry adapter. Class B, no pipeline changes.
static bool orderState(const DWORD* rs) {
    return ::grassopaque::allowed(opaqueState(rs)) && rs[D3DRS_ZFUNC]==D3DCMP_LESSEQUAL &&
           !rs[D3DRS_DEPTHBIAS] && !rs[D3DRS_SLOPESCALEDEPTHBIAS];
}

static bool planOrder(VulkanDevice::ApiState& a, Word vertices, Word count, ::grassorder::Plan& plan) {
    const auto step=grass::Layout(vertices).triangles;
    return step && a.vp.MinZ==0 && a.vp.MaxZ==1 && orderState(a.rs) &&
           ::grassorder::select(plan,a.vsF,count/step,a.vb[0]->bench.silhouette);
}

struct OrderCount {
    std::uint64_t commands{},moved{};
    ~OrderCount() {
        if (commands) std::fprintf(stderr,"OrderActive commands=%llu moved=%llu\n",
            (unsigned long long)commands,(unsigned long long)moved);
    }
};
static OrderCount orderCount;

// The frontend supplies only the changed indices. Copy original rows
// from the worker just before the draw. No command retains API pointers.
static void emitOrder(VulkanDevice& device, Word vertices, Word count,
                      const ::grassorder::Plan& plan, bool forceReference) {
    auto* d=&device;
    const auto first=plan.begin,n=plan.end-plan.begin;
    device.EmitData(plan.index+first,n,[=](const void* data) {
        const auto* indices=static_cast<const std::uint8_t*>(data);
        const auto phase=::vegetation::phase();
        const bool audit=phase || ::grassopaque::proof();
        const bool ref=forceReference || ::shaderpair::reference(d->m_uiPresents+1,phase);
        const bool valid=orderState(d->m_adwRS) && d->m_kActiveQueries.empty();
        auto* rows=d->m_afVSConstF+20;
        grass::Register before[grass::kCapacity],after[grass::kCapacity];
        if (!valid) ++opaqueCounts.fallbacks;
        if (audit) {
            ::grassopaque::workerMode=valid ? (ref ? 1u : 3u) : 0u;
            ::grassopaque::recorded=false;
            std::uint64_t hash=(std::uint64_t(first)<<32)|n;
            for (Word i=0;i<n;++i) hash=(hash^indices[i])*1099511628211ull;
            ::grassorder::stamp=hash;
        }
        if (!ref && valid) {
            std::memcpy(before,rows+first,n*sizeof(*before));
            Word moved=0;
            for (Word i=0;i<n;++i) {
                if (audit && Word(indices[i])-first>=n) std::abort();
                moved+=indices[i]!=first+i;
                std::memcpy(after[i],rows[indices[i]],sizeof(*after));
            }
            if (audit && (!moved || !std::memcmp(before,after,n*sizeof(*after)))) std::abort();
            ++orderCount.commands;
            orderCount.moved+=moved;
            if (FAILED(d->W_SetVertexShaderConstantF(20+first,*after,n))) std::abort();
            if (audit && std::memcmp(rows+first,after,n*sizeof(*after))) std::abort();
        }
        const auto hr=d->W_DrawIndexedPrimitive(D3DPT_TRIANGLELIST,0,0,vertices,0,count);
        if (!ref && valid) {
            if (FAILED(d->W_SetVertexShaderConstantF(20+first,*before,n))) std::abort();
            if (audit && std::memcmp(rows+first,before,n*sizeof(*before))) std::abort();
            ++opaqueCounts.draws;
            opaqueCounts.triangles+=count;
        }
        if (audit) {
            if (!valid || FAILED(hr) || !::grassopaque::recorded) std::abort();
            ::grassopaque::workerMode=0;
            ::grassorder::stamp=0;
        }
    });
}
