// Diagnostic-only paired replay. Pick an ordinal using the previous
// frame's population to avoid measuring just the first blades or trees.
static bool selectReplay(VulkanDevice& d, unsigned tag) {
    auto& a = d.m_kApi;
    if ((tag != 15 && tag != 406) || a.vp.Width < 1280 || !a.rt[0] || a.rt[1] || !a.ds ||
        !a.rs[D3DRS_ZENABLE] || a.rs[D3DRS_STENCILENABLE]) return false;
    struct Population {
        uint64_t frame{};
        unsigned seen{}, wanted{};
    };
    static Population populations[2];
    auto& p = populations[tag == 15];
    const uint64_t frame = d.m_uiApiFrame;
    const unsigned step = a.vp.Width > 2000 ? 2 : 12;
    if (frame != p.frame) {
        const auto seed = uint32_t(frame * 2654435761u);
        p.wanted = p.seen ? (seed ^ (seed >> 13)) % p.seen : 0;
        p.seen = 0;
        p.frame = frame;
    }
    const auto index = p.seen++;
    if (frame%step || ((frame/step)%2 == 0) != (tag == 15) || index != p.wanted) return false;
    bool ok = false;
    d.SyncExec([&] { ok = fragment::eligible(d, tag); });
    return ok;
}

static bool replayDepth(VulkanDevice& d, D3DPRIMITIVETYPE type, INT base, Word minimum,
                        Word vertices, Word start, Word count) {
    if (!count || !selectReplay(d, ::scenetrace::current())) return false;
    Snapshot colour, depth;
    if (!colour.save(d, d.m_kApi.rt[0], false) || !depth.save(d, d.m_kApi.ds, true)) std::abort();
    const Plan draw{start, count, nullptr, false};
    static uint32_t serial{};
    const auto id = ++serial;
    d.Emit([id] { fragment::replay() = {id, 1}; });
    submit(d, draw, type, base, minimum, vertices);
    if (!colour.copy(d, true) || !depth.copy(d, true)) std::abort();
    d.Emit([id] { fragment::replay() = {id, 0}; });
    submit(d, draw, type, base, minimum, vertices);
    d.Emit([] { fragment::replay() = {}; });
    return true;
}
