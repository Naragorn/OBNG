// Called once per shader build, including the worker queue.
static bool buildVegetation(VulkanDevice& d, ShaderModule& m, const std::string& glsl,
                            const char* name, bool timed) {
    using namespace ::vegetation;
    const auto kind = m.pixel ? identify(glsl) : Kind::Other;
    if (allowed(kind, grass(), leaves(), d.m_bBenchDemote)) {
        const auto candidate = early(glsl, kind);
        if (!candidate.empty() && d.CompileModule(candidate, true, name, m, timed)) {
            if (proof()) {
                ShaderModule reference;
                if (!d.CompileModule(glsl, true, name, reference, false)) std::abort();
                if (m.psInMask != reference.psInMask) std::abort();
                m.benchOriginal = reference.module;
            }
            fprintf(stderr, "EarlyStage %s ready proof=%u\n",
                    kind == Kind::Grass ? "grass" : "leaves", unsigned(proof()));
            if (proof()) fprintf(stderr, "EarlyCompiled bytes=%zu\n", glsl.size());
            return true;
        }
        fprintf(stderr, "EarlyStage fallback\n");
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
