static bool useMaskLod(VulkanDevice& d) {
    auto* tex=d.StorageOf(d.m_apTextures[2]);
    if (!tex || tex->faces!=1 || tex->depth!=1 || !tex->hasImage) return false;
    const auto& s=d.m_adwSS[2];
    return ::shadowlod::supported({tex->width,tex->height,static_cast<unsigned>(tex->img.format),
        tex->levels,tex->samples,s[D3DSAMP_MINFILTER],s[D3DSAMP_MAGFILTER],s[D3DSAMP_MIPFILTER],
        s[D3DSAMP_MAXMIPLEVEL],s[D3DSAMP_MIPMAPLODBIAS],static_cast<unsigned>(GetAnisotropy())});
}

static bool canSampleMask(const ShaderModule& shader) {
    if (!shader.pixel || shader.ff || !shader.owner || shader.bench!=::benchgeo::Shader::GrassPS) return false;
    auto* ps=static_cast<VkPixelShaderObj*>(shader.owner);
    return &ps->m_kModule==&shader && ps->m_pDevice && useMaskLod(*ps->m_pDevice);
}
