// Sample only the reviewed blended pixel program. The projection gate is
// used solely to spend the readbacks on the scripted road view.
static bool sampleGradient(VulkanDevice& d, unsigned tag) {
    auto& a=d.m_kApi;
    if (tag!=406 || !a.vs || !a.ps || !a.rs[D3DRS_ALPHABLENDENABLE] ||
        static_cast<VkVertexShaderObj*>(a.vs)->m_kModule.bench!=Shader::GrassVS ||
        static_cast<VkPixelShaderObj*>(a.ps)->m_kModule.bench!=Shader::GrassPS) return false;
    static uint64_t nextFrame{};
    static unsigned seen{},attempts{};
    if (attempts>=16 || paintedAlpha[1]>=7 || d.m_uiApiFrame<nextFrame) return false;
    for (Word i : {9u,10u,12u}) {
        const auto& row=a.vsF[i];
        if (!(std::abs(-108139*row[0]-8618*row[1]+7110*row[2]+row[3])<384)) return false;
    }
    if (++seen%43!=3) return false;
    ++attempts;
    nextFrame=d.m_uiApiFrame+3;
    return true;
}
