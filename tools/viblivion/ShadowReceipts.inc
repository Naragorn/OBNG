// Private worker receipts for the two opt-in shadow lookup variants.
namespace {
struct ShadowReceipts {
    uint64_t original{},candidate{},fallback{};
    ~ShadowReceipts() {
        if (original || candidate || fallback)
            std::fprintf(stderr,"ShadowReceipts original=%llu candidate=%llu fallback=%llu\n",
                         static_cast<unsigned long long>(original),
                         static_cast<unsigned long long>(candidate),
                         static_cast<unsigned long long>(fallback));
    }

    void mark(VulkanDevice& d,const ShaderModule& shader,const PipelineKey& key) {
        const auto control=::shaderpair::reference(d.m_uiPresents+1,::vegetation::phase());
        if (key.ps==shader.benchOriginal) {
            if (control) ++original;
            else ++fallback;
        } else if (key.ps==shader.module && !control) ++candidate;
        else std::abort();
    }
};
} // namespace
