static VkShaderModule selectVegetation(const ShaderModule& shader) {
    if (!shader.benchOriginal) {
        if (::benchalpha::generic() && ::vegetation::proof()) {
            fprintf(stderr, "EarlyProof missing original module\n");
            std::abort();
        }
        return shader.module;
    }
    return ::benchalpha::generic() ? shader.benchOriginal : shader.module;
}
