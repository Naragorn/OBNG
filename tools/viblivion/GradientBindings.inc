// Diagnostic worker-side receipts for the two shadow lookups. A change
// in either binding's shape or sampling state starts a new span.
namespace {
struct GradientBindings {
    struct Stage {
        uint32_t width,height,format,levels,minFilter,magFilter,mipFilter,bias,first,aniso,forced;
    };
    struct Span { uint32_t draws,vertices; Stage state[2]; };
    static_assert(sizeof(Span)==96);
    Span spans[4096]{};
    unsigned used{};
    unsigned routed[2]{};

    ~GradientBindings() {
        if (!used) return;
        if (routed[0] || routed[1])
            std::fprintf(stderr,"CanopyChecks original=%u candidate=%u\n",routed[0],routed[1]);
        auto* out=std::fopen("gradient-bindings.bin","wbx");
        if (!out || std::fwrite(spans,sizeof(Span),used,out)!=used || std::fclose(out)) std::abort();
    }

    static Stage read(VulkanDevice& d,unsigned stage) {
        auto* tex=d.StorageOf(d.m_apTextures[stage]);
        if (!tex) return {};
        const auto& s=d.m_adwSS[stage];
        return {tex->width,tex->height,static_cast<uint32_t>(tex->img.format),tex->levels,
                s[D3DSAMP_MINFILTER],s[D3DSAMP_MAGFILTER],s[D3DSAMP_MIPFILTER],
                s[D3DSAMP_MIPMAPLODBIAS],s[D3DSAMP_MAXMIPLEVEL],s[D3DSAMP_MAXANISOTROPY],
                static_cast<uint32_t>(GetAnisotropy())};
    }

    void append(VulkanDevice& d,uint32_t count) {
        const Stage now[2]={read(d,1),read(d,2)};
        if (!used || std::memcmp(spans[used-1].state,now,sizeof(now))) {
            if (used>=4096) std::abort();
            std::memcpy(spans[used++].state,now,sizeof(now));
        }
        auto& current=spans[used-1];
        if (count>UINT32_MAX-current.vertices) std::abort();
        ++current.draws;
        current.vertices+=count;
    }
};
} // namespace
