// Shader-build time only. The original module is needed solely for the
// in-game differential replay. Its input interface must be unchanged.
static bool buildVegetation(VulkanDevice& d, ShaderModule& m, const std::string& glsl,
                            const char* name, bool timed) {
    using namespace ::vegetation;
    m.benchFog = false;
    const auto kind = m.pixel ? identify(glsl) : Kind::Other;
    const bool fog = allowed(kind, fogGrass(), fogLeaves(), true);
    if (fog || allowed(kind, grass(), leaves(), d.m_bBenchDemote)) {
        const auto candidate = fog ? ::benchfog::specialize(glsl) : early(glsl, kind);
        if (!candidate.empty() && d.CompileModule(candidate, true, name, m, timed)) {
            m.benchFog = fog;
            if (proof() || phase()) {
                ShaderModule reference;
                if (!d.CompileModule(glsl, true, name, reference, false)) std::abort();
                if (m.psInMask != reference.psInMask) std::abort();
                m.benchOriginal = reference.module;
            }
            fprintf(stderr, "%sStage %s ready proof=%u\n", fog ? "Fog" : "Early",
                    kind == Kind::Grass ? "grass" : "leaves", unsigned(proof()));
            if (proof()) fprintf(stderr, "EarlyCompiled bytes=%zu\n", glsl.size());
            return true;
        }
        fprintf(stderr, "%sStage fallback\n", fog ? "Fog" : "Early");
    }
    return d.CompileModule(glsl, m.pixel, name, m, timed);
}

static void releaseOriginal(VulkanDevice* d, VkShaderModule h) {
    if (!h) return;
    {
        std::lock_guard<std::mutex> lock(d->m_kModuleMapMutex);
        d->m_kPsInMask.erase(h);
    }
    d->Emit([d, h] {
        d->PurgeModule(h);
        vkDestroyShaderModule(d->m_hDevice, h, nullptr);
    });
}
