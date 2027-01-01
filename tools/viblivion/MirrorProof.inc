// Read only after the diagnostic readback has fenced all earlier uploads.
static uint64_t mirrorBuffer(VkBufferObj* buffer,uint64_t offset,uint64_t size) {
    if (!buffer || buffer->m_bLocked || !size || size>1024 || offset>buffer->m_uiLength ||
        size>buffer->m_uiLength-offset) return 0;
    const auto* p=buffer->m_pShadow ? buffer->m_pShadow : buffer->m_kCurrent.mapped;
    return p ? HashBytes(p+offset,size) : 0;
}

static void mirrorShape(VulkanDevice& d,unsigned id,INT base,Word minimum,Word vertices,Word start) {
    const auto& a=d.m_kApi;
    const auto stride=a.vbStride[0];
    const auto elem=a.ib && a.ib->m_eFormat==D3DFMT_INDEX16 ? 2u : 4u;
    const auto first=int64_t(base)+minimum;
    const auto vb=stride<=256 && first>=0 ?
        mirrorBuffer(a.vb[0],a.vbOffset[0]+uint64_t(first)*stride,uint64_t(vertices)*stride) : 0;
    const auto ib=mirrorBuffer(a.ib,uint64_t(start)*elem,6*elem);
    const auto decl=a.decl ? static_cast<VkVertexDeclObj*>(a.decl)->m_uiHash : 0;
    auto h=[](uint64_t v){return static_cast<unsigned long long>(v);};
    std::fprintf(stderr,"MirrorShape id=%u decl=%016llx vb=%016llx ib=%016llx elem=%u min=%u "
                 "clip=%u u=%u v=%u c0to3=%016llx c4=%016llx c5=%016llx c6=%016llx\n",
                 id,h(decl),h(vb),h(ib),elem,minimum,a.rs[D3DRS_CLIPPLANEENABLE],
                 a.ss[0][D3DSAMP_ADDRESSU],a.ss[0][D3DSAMP_ADDRESSV],h(HashBytes(a.vsF,64)),
                 h(HashBytes(a.vsF[4],16)),h(HashBytes(a.vsF[5],16)),h(HashBytes(a.vsF[6],16)));
}

// Diagnostic only. Test a format-preserving copy in a scratch surface.
// The actual UI and window continue to consume the original shader draw.
static bool mirrorControl(VulkanDevice& d,D3DPRIMITIVETYPE type,INT base,Word minimum,
                          Word vertices,Word start,Word count) {
    auto& a=d.m_kApi;
    if (!::mirrorbench::left || !a.rt[0] || !a.ps || type!=D3DPT_TRIANGLELIST || count!=2) return false;
    using Clock=std::chrono::steady_clock;
    static const auto epoch=Clock::now();
    const double seconds=std::chrono::duration<double>(Clock::now()-epoch).count();
    static const unsigned at[]={14,22,32,55,61,66};
    static unsigned i{};
    if (i>=6 || seconds<at[i]) return false;
    auto* src=static_cast<VkSurfaceObj*>(::mirrorbench::left);
    auto* dst=static_cast<VkSurfaceObj*>(a.rt[0]);
    if (src->Width()!=dst->Width() || src->Height()!=dst->Height() || src==dst ||
        src->m_pStorage->img.format!=dst->m_pStorage->img.format || src->m_pStorage->samples!=1 ||
        dst->m_pStorage->samples!=1) return false;
    const auto id=i++;
    d.SyncExec([&] {
        if (FAILED(d.W_DrawIndexedPrimitive(type,base,minimum,vertices,start,count))) std::abort();
        const auto& s=d.m_adwRS;
        const auto& t=d.m_adwSS[0];
        auto hash=[](auto* shader){ return static_cast<unsigned long long>(shader ? shader->m_kModule.hash : 0); };
        std::fprintf(stderr,"MirrorState id=%u vs=%016llx ps=%016llx bb=%u bound=%u format=%u "
                     "write=%u z=%u stencil=%u blend=%u alpha=%u fog=%u scissor=%u srgb=%u "
                     "min=%u mag=%u mip=%u decode=%u vb=%u n=%u base=%d start=%u\n",
                     id,hash(d.m_pVS),hash(d.m_pPS),unsigned(dst==d.m_pBackBuffer),
                     unsigned(src->m_pStorage==d.m_akStageTex[0].storage),unsigned(dst->m_pStorage->img.format),
                     s[D3DRS_COLORWRITEENABLE],s[D3DRS_ZENABLE],s[D3DRS_STENCILENABLE],s[D3DRS_ALPHABLENDENABLE],
                     s[D3DRS_ALPHATESTENABLE],s[D3DRS_FOGENABLE],s[D3DRS_SCISSORTESTENABLE],s[D3DRS_SRGBWRITEENABLE],
                     t[D3DSAMP_MINFILTER],t[D3DSAMP_MAGFILTER],t[D3DSAMP_MIPFILTER],t[D3DSAMP_SRGBTEXTURE],
                     a.vbStride[0],vertices,base,start);
    });
    Snapshot scratch;
    if (!scratch.save(d,dst,false) || FAILED(d.StretchRect(src,nullptr,scratch.backup,nullptr,D3DTEXF_NONE)))
        std::abort();
    const auto ref=scratch.read(d,false,0x55);
    const auto copy=scratch.read(d,true,0xaa);
    mirrorShape(d,id,base,minimum,vertices,start);
    if (ref.size()!=copy.size() || ref.size()!=size_t(dst->Width())*dst->Height()*4) std::abort();
    size_t rgb{},alpha{},nonzero{};
    unsigned maximum{};
    for (size_t j=0;j<ref.size();++j) {
        if (ref[j]) ++nonzero;
        if (ref[j]==copy[j]) continue;
        if (j%4==3) ++alpha; else ++rgb;
        maximum=std::max(maximum,unsigned(std::abs(int(ref[j])-int(copy[j]))));
    }
    std::fprintf(stderr,"MirrorProof id=%u size=%ux%u bytes=%zu nonzero=%zu rgb=%zu alpha=%zu max=%u\n",
                 id,dst->Width(),dst->Height(),ref.size(),nonzero,rgb,alpha,maximum);
    return true;
}
