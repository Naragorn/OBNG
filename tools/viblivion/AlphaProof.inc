// Diagnostic private build only. Replay an indexed pass against both
// pipelines without changing its vertices, depth, constants or textures.
static bool sampleAlpha(VulkanDevice::ApiState& a, unsigned tag) {
    if (!a.rt[0] || a.rt[1] || !a.ds || a.vp.Width < 1280 || a.rs[D3DRS_STENCILENABLE]) return false;
    const auto key = ::benchalpha::mode(true, a.rs[D3DRS_ALPHATESTENABLE], a.rs[D3DRS_ALPHAFUNC]);
    if (key < 2) return false;
    using Clock = std::chrono::steady_clock;
    static const auto epoch = Clock::now();
    const auto elapsed = Clock::now()-epoch;
    if (elapsed < std::chrono::seconds(12) || elapsed > std::chrono::seconds(65)) return false;
    const bool late = elapsed > std::chrono::seconds(43);
    const unsigned kind = tag == 406 ? 0 : tag == 15 ? 1 : key == 5 ? 2 : 3;
    static unsigned seen[2][4]{};
    const auto i = ++seen[late][kind];
    return i == 1 || i == 7 || i == 34 || i == 127 || i == 809;
}

static bool compareAlpha(VulkanDevice& d, D3DPRIMITIVETYPE type, INT base, Word minimum,
                         Word vertices, Word start, Word count) {
    const auto tag = ::scenetrace::current();
    if (!::benchalpha::enabled() || !count || !sampleAlpha(d.m_kApi, tag)) return false;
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
    fprintf(stderr, "AlphaProof tag=%u func=%u size=%ux%u touched=%zu colour=%zu depth=%zu\n",
            tag, unsigned(d.m_kApi.rs[D3DRS_ALPHAFUNC]), colour.desc.Width, colour.desc.Height,
            touched, diff, dz);
    return true;
}
