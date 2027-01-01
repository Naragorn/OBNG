#include "GrassPlacement.h"
// Shader-build time only. Retain the original for replays and paired profiles.
// Both versions must use the same fragment input interface.
static bool buildVegetation(VulkanDevice& d, ShaderModule& m, const std::string& glsl,
                            const char* name, bool timed) {
    using namespace ::vegetation;
    m.benchFog = false;
    if (!m.pixel && m.bench == ::benchgeo::Shader::GrassVS && grassplacement::enabled()) {
        auto adjusted = grassplacement::corrected(glsl);
        if (!adjusted.empty() && d.CompileModule(adjusted, false, name, m, timed)) {
            fprintf(stderr, "GrassPlacement relative table active\n");
            return true;
        }
        fprintf(stderr, "GrassPlacement fallback\n");
    }
    const auto kind = m.pixel ? identify(glsl) : Kind::Other;
    // Same module on both paths. Only the fragment pipeline key changes.
    m.benchWave = d.m_bBenchWave && allowed(kind, waveGrass(), waveLeaves(), true);
    if (m.benchWave) {
        if (!d.CompileModule(glsl, true, name, m, timed)) return false;
        fprintf(stderr, "WaveStage %s ready proof=%u\n",
                kind == Kind::Grass ? "grass" : "leaves", unsigned(proof()));
        if (proof()) fprintf(stderr, "EarlyCompiled bytes=%zu\n", glsl.size());
        return true;
    }
    // Both fog variants differed in repeated XR replays. Only diagnostic use is safe.
    const bool fog = proof() && allowed(kind, fogGrass(), fogLeaves(), true);
    const bool grouped = ::grassquad::enabled(quad(), d.m_bBenchQuad, kind);
    const bool dual = d.m_bBenchDual && kind != Kind::Other;
    const bool masked = kind != Kind::Other && maskCoverage();
    if (masked || dual || grouped || fog || allowed(kind, grass(), leaves(), d.m_bBenchDemote)) {
        const char* label = masked ? "Mask" : dual ? "Dual" : grouped ? "Quad" : fog ? "Fog" : "Early";
        const auto candidate = masked ? sampleCoverage(glsl) : dual ? dualTests(glsl) : grouped ? ::grassquad::specialize(glsl)
                             : fog ? ::benchfog::specialize(glsl) : early(glsl, kind);
        if (!candidate.empty() && d.CompileModule(candidate, true, name, m, timed)) {
            m.benchFog = fog;
            if (proof() || phase() || dual || masked) {
                ShaderModule reference;
                if (!d.CompileModule(glsl, true, name, reference, false)) std::abort();
                if (m.psInMask != reference.psInMask) std::abort();
                m.benchOriginal = reference.module;
            }
            fprintf(stderr, "%sStage %s ready proof=%u\n", label,
                    kind == Kind::Grass ? "grass" : "leaves", unsigned(proof()));
            if (proof()) fprintf(stderr, "EarlyCompiled bytes=%zu\n", glsl.size());
            return true;
        }
        fprintf(stderr, "%sStage fallback\n", label);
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
