// Diagnostic private build only. Replay an indexed pass against both
// pipelines without changing its vertices, depth, constants or textures.
static unsigned paintedAlpha[2]{};

static bool sampleAlpha(VulkanDevice& d, unsigned tag) {
    auto& a = d.m_kApi;
    if (!a.rt[0] || a.rt[1] || !a.ds || a.vp.Width < 1280 || a.rs[D3DRS_STENCILENABLE]) return false;
    const auto key = ::benchalpha::mode(true, a.rs[D3DRS_ALPHATESTENABLE], a.rs[D3DRS_ALPHAFUNC]);
    if (key < 2) return false;
    using Clock = std::chrono::steady_clock;
    static const auto epoch = Clock::now();
    const auto elapsed = Clock::now()-epoch;
    // Each stereo readback copies hundreds of MiB. Never block the
    // renderer with a burst of them in one frame, even for a proof.
    if (tag != 15 && tag != 406) return false;
    const bool grass = tag == 406;
    if (paintedAlpha[grass] >= 2 || elapsed > std::chrono::seconds(66)) return false;
    if (grass ? elapsed < std::chrono::seconds(51)
              : (elapsed < std::chrono::seconds(21) || elapsed > std::chrono::seconds(34))) return false;
    static uint64_t nextFrame{};
    if (d.m_uiApiFrame < nextFrame) return false;
    static unsigned seen[2]{}, trials[2]{};
    if (trials[grass] >= 7 || ++seen[grass] % 37 != 3) return false;
    ++trials[grass];
    nextFrame = d.m_uiApiFrame + 3;
    return true;
}

static bool compareAlpha(VulkanDevice& d, D3DPRIMITIVETYPE type, INT base, Word minimum,
                         Word vertices, Word start, Word count) {
    const auto tag = ::scenetrace::current();
    if (!::benchalpha::enabled() || !count || !sampleAlpha(d, tag)) return false;
    Snapshot colour, depth;
    if (!colour.save(d, d.m_kApi.rt[0], false) || !depth.save(d, d.m_kApi.ds, true)) {
        fprintf(stderr, "AlphaProof snapshot failed\n");
        return false;
    }
    const Plan draw{start, count, nullptr, false};
    d.Emit([] { ::benchalpha::generic() = true; });
    submit(d, draw, type, base, minimum, vertices);
    d.Emit([] { ::benchalpha::generic() = false; });
    const auto reference = colour.read(d, false, 0x55);
    const auto touched = differences(reference, colour.read(d, true, 0x11));
    const auto z = depth.read(d, false, 0x55);
    if (!colour.copy(d, true) || !depth.copy(d, true)) std::abort();
    submit(d, draw, type, base, minimum, vertices);
    const auto diff = differences(reference, colour.read(d, false, 0xaa));
    const auto dz = differences(z, depth.read(d, false, 0xaa));
    if (touched) ++paintedAlpha[tag == 406];
    fprintf(stderr, "AlphaProof tag=%u func=%u size=%ux%u touched=%zu colour=%zu depth=%zu\n",
            tag, unsigned(d.m_kApi.rs[D3DRS_ALPHAFUNC]), colour.desc.Width, colour.desc.Height,
            touched, diff, dz);
    return true;
}
