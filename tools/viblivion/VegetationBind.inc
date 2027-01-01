static VkShaderModule selectVegetation(const ShaderModule& shader, uint64_t frame) {
    if (!shader.benchOriginal) {
        if (!shader.benchWave && ::benchalpha::generic() && ::vegetation::proof()) {
            fprintf(stderr, "EarlyProof missing original module\n");
            std::abort();
        }
        return shader.module;
    }
    const auto original = ::benchalpha::generic() || ::shaderpair::reference(frame, ::vegetation::phase());
    return original ? shader.benchOriginal : shader.module;
}

// Called once per draw before looking up the combined graphics pipeline.
// The pipeline and the fragment library use the same alphaTest byte.
static uint8_t fogKey(const ShaderModule& shader, const DWORD* states, bool original) {
    const auto alpha = ::benchalpha::key(states[D3DRS_ALPHATESTENABLE], states[D3DRS_ALPHAFUNC]);
    if (!shader.benchFog) return alpha;
    const auto enabled = states[D3DRS_FOGENABLE] != 0;
    const auto table = states[D3DRS_FOGTABLEMODE];
    const auto key = ::benchfog::key(alpha, true, original, enabled, table);
    if (::vegetation::proof()) {
        // Worker and readback use the same queue. Report exactly the two
        // pipeline keys used in the replay, with no logging during timing.
        static thread_local bool pending{};
        if (original || pending) {
            fprintf(stderr, "FogBind reference=%u alpha=%u enabled=%u table=%u key=%u\n",
                    unsigned(original), unsigned(alpha), unsigned(enabled), unsigned(table), unsigned(key));
            pending = original;
        }
    }
    return key;
}

static void setVegetation(PipelineKey& k, const ShaderModule& shader, const DWORD* states, uint64_t frame, bool profile) {
    // A single interpolated depth is not a substitute for per-sample Z.
    if (shader.benchOriginal && k.samples > 1 && (::vegetation::dualDepth() || ::vegetation::maskCoverage())) {
        if (::vegetation::proof() || ::vegetation::phase()) std::abort();
        k.ps = shader.benchOriginal;
    } else {
        k.ps = selectVegetation(shader, frame);
    }
    k.alphaTest = fogKey(shader, states, k.ps == shader.benchOriginal);
    if (shader.benchWave) {
        const bool ref = ::benchalpha::generic() || ::shaderpair::reference(frame, ::vegetation::phase());
        k.alphaTest = ::wave::key(k.alphaTest, true, ref, k.samples);
        if (::vegetation::proof()) {
            static thread_local bool pending{};
            if (ref || pending) {
                fprintf(stderr, "WaveBind reference=%u key=%u\n", unsigned(ref), unsigned(k.alphaTest));
                pending = ref;
            }
        }
    }
    if (profile && ::vegetation::coverage() && fragment::replay().mode == 1) k.alphaTest = 0;
}

#include "ShaderPairs.inc"
