// Diagnostic runs only. Compare one submission with and without filtering
// against the very same colour/depth inputs. Never time a diagnostic run.
struct Snapshot {
    Surface* target{};
    Surface* backup{};
    D3DSURFACE_DESC desc{};
    ~Snapshot() { if (backup) backup->Release(); }

    bool copy(VulkanDevice& d, bool restore) {
        HRESULT hr = D3DERR_INVALIDCALL;
        d.SyncExec([&] {
            hr = d.W_StretchRect(restore ? backup : target, nullptr, restore ? target : backup,
                                 nullptr, D3DTEXF_NONE);
        });
        return SUCCEEDED(hr);
    }

    bool save(VulkanDevice& d, Surface* source, bool depth) {
        target = source;
        if (!source || FAILED(source->GetDesc(&desc)) || desc.MultiSampleType != D3DMULTISAMPLE_NONE)
            return false;
        auto w = desc.Width, h = desc.Height;
        auto hr = depth ? d.CreateDepthStencilSurface(w,h,desc.Format,D3DMULTISAMPLE_NONE,0,FALSE,&backup,nullptr)
                        : d.CreateRenderTarget(w,h,desc.Format,D3DMULTISAMPLE_NONE,0,FALSE,&backup,nullptr);
        return SUCCEEDED(hr) && backup && copy(d, false);
    }

    std::vector<Byte> read(VulkanDevice& d, bool before, Byte fill) {
        auto* obj = static_cast<VkSurfaceObj*>(before ? backup : target);
        auto& store = *obj->m_pStorage;
        std::vector<Byte> out(store.SubSize(obj->Level()), fill);
        d.SyncExec([&] {
            d.W_ReadbackSub(store, obj->m_uiSub, out.data(), store.SubPitch(obj->Level()));
        });
        return out;
    }
};

static size_t differences(const std::vector<Byte>& a, const std::vector<Byte>& b) {
    if (a.empty() || a.size() != b.size()) return size_t(-1);
    size_t diff = 0;
    for (size_t i = 0; i < a.size(); ++i) diff += a[i] != b[i];
    return diff;
}

static bool compare(VulkanDevice& d, const Plan& result, D3DPRIMITIVETYPE type, INT base,
                    Word minimum, Word vertices, Word start, Word count) {
    const unsigned kind = !result.selection ? 2 : result.fused ? 1 : 0;
    // Loading frames contain many completely occluded draws. Sample again
    // after the scripted trip, until two draws actually touch the target.
    if (!result.count || !d.m_kApi.rt[0] || d.m_kApi.vp.Width < 1280) return false;
    using Clock = std::chrono::steady_clock;
    static const auto epoch = Clock::now();
    const auto now = Clock::now() - epoch;
    const bool late = now > std::chrono::seconds(51);
    static unsigned seen[2][3]{}, painted[2][3]{};
    auto& successes = painted[late][kind];
    if (successes >= 2 || now > std::chrono::seconds(65)) return false;
    const auto sample = ++seen[late][kind];
    // Fused colour draws can disappear after the initial cell. At desktop
    // resolution the first three sparse samples were all behind other geometry.
    const bool nearStart = kind == 1 && d.m_kApi.vp.Width == 1280 && sample <= 48;
    const bool early = nearStart || sample == 3 || sample == 143 || sample == 951;
    if (late ? (sample > 12*43 || sample % 43 != 3) : !early) return false;
    const char* label = kind == 2 ? "grass" : kind ? "fused" : "layer";
    Snapshot colour, depth;
    if (!colour.save(d, d.m_kApi.rt[0], false) || (kind == 2 && !depth.save(d, d.m_kApi.ds, true))) {
        fprintf(stderr, "GeometryProof %s failed to snapshot\n", label);
        return false;
    }
    submit(d, {start, count, nullptr, false}, type, base, minimum, vertices);
    const auto original = colour.read(d, false, 0x55);
    const auto touched = differences(original, colour.read(d, true, 0x11));
    std::vector<Byte> z;
    if (kind == 2) z = depth.read(d, false, 0x55);
    if (!colour.copy(d, true) || (kind == 2 && !depth.copy(d, true))) {
        fprintf(stderr, "GeometryProof %s failed to restore\n", label);
        std::abort();
    }
    submit(d, result, type, base, minimum, vertices);
    const auto diff = differences(original, colour.read(d, false, 0xaa));
    const auto dz = kind == 2 ? differences(z, depth.read(d, false, 0xaa)) : 0;
    if (touched) ++successes;
    fprintf(stderr, "GeometryProof %s %ux%u kept=%u touched=%zu colour=%zu depth=%zu\n",
            label, colour.desc.Width, colour.desc.Height, result.count, touched, diff, dz);
    return true;
}
