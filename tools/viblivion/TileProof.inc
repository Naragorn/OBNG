// Backup is expensive at full eye size. Draw both versions only for
// nearby, full batches and require a worker receipt for every comparison.
static bool sampleTiles(VulkanDevice& d, unsigned tag, unsigned indices) {
    auto& a = d.m_kApi;
    using Clock = std::chrono::steady_clock;
    static const auto epoch = Clock::now();
    if (tag != 406 || !a.rt[0] || a.rt[1] || !a.ds || !a.vs || !a.ps ||
        a.vp.Width < 1280 || a.rs[D3DRS_STENCILENABLE] || !a.rs[D3DRS_ALPHABLENDENABLE] ||
        !a.rs[D3DRS_ALPHATESTENABLE] || a.rs[D3DRS_ALPHAFUNC] != D3DCMP_GREATER) return false;
    const auto elapsed = Clock::now()-epoch;
    static unsigned seen{}, attempts{};
    static uint64_t nextFrame{};
    if (elapsed < std::chrono::seconds(50) || elapsed > std::chrono::seconds(66) ||
        d.m_uiApiFrame < nextFrame || attempts >= 8 || paintedAlpha[1] >= 3) return false;
    if (static_cast<VkVertexShaderObj*>(a.vs)->m_kModule.bench != Shader::GrassVS ||
        static_cast<VkPixelShaderObj*>(a.ps)->m_kModule.bench != Shader::GrassPS ||
        !::grasstile::nearby(a.vsF,indices)) return false;
    if (++seen < 1+(attempts*3)%7) return false;
    nextFrame = d.m_uiApiFrame+3;
    seen = 0;
    ++attempts;
    return true;
}
