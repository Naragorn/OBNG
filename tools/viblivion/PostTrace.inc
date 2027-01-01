// Private worker trace. Keep the two extra timestamps inside the existing
// rendering scope. Include every untagged interval in the residual.
namespace posttrace {
namespace {
struct Row {
    uint64_t frame;
    double ms;
    uint64_t shader;
    uint32_t category, count, flags, width, height, format;
    struct Image { uint32_t width, height, format; } input[4];
};
static_assert(sizeof(Row)==96);
constexpr uint32_t capacity=1u<<20;
Row tags[kFrames][VulkanDevice::kProfQueries]{};
Row* rows{};

void openTrace() {
    if (!::postbench::enabled()) return;
    const auto size=capacity*sizeof(Row);
    const int fd=::open("post.bin",O_RDWR | O_CREAT | O_EXCL,0600);
    if (fd<0 || ftruncate(fd,size)) std::abort();
    auto* mem=mmap(nullptr,size,PROT_READ | PROT_WRITE,MAP_SHARED,fd,0);
    close(fd);
    if (mem==MAP_FAILED) std::abort();
    rows=static_cast<Row*>(mem);
}

void reset(unsigned slot, unsigned index) {
    if (!rows) return;
    if (index>=VulkanDevice::kProfQueries) std::abort();
    tags[slot][index]={};
}

void record(unsigned slot, unsigned index, uint64_t frame, unsigned category, double ms) {
    if (!rows || (category!=3 && category!=4)) return;
    const auto next=rows[0].frame+1;
    if (next>=capacity || (tags[slot][index].category && tags[slot][index].category!=category)) std::abort();
    auto& r=rows[next];
    r=tags[slot][index];
    r.frame=frame;
    r.ms=ms;
    r.category=category;
    rows[0].frame=next;
}
} // namespace

bool draw(VulkanDevice& d, uint64_t hash, bool indexed, uint32_t count, uint32_t first, int32_t base) {
    const auto category=d.m_iCategory;
    if (!rows || !count || (category!=3 && category!=4)) return false;
    auto& prof=d.m_akSlotProf[d.m_uiFrame];
    const auto i=prof.used;
    d.ProfMark(category);
    if (prof.used!=i+1) std::abort();
    auto& tag=tags[d.m_uiFrame][i];
    tag.category=category;
    tag.shader=hash;
    tag.count=count;
    tag.width=d.m_kViewport.Width;
    tag.height=d.m_kViewport.Height;
    if (const auto* target=d.m_apRT[0]) tag.format=target->m_pStorage->img.format;
    const auto& s=d.m_adwRS;
    tag.flags=unsigned(indexed) | ((s[D3DRS_ALPHABLENDENABLE]!=0)<<1) | ((s[D3DRS_ALPHATESTENABLE]!=0)<<2)
              | ((s[D3DRS_ZENABLE]!=0)<<3) | ((s[D3DRS_ZWRITEENABLE]!=0)<<4);
    for (unsigned j=0;j<4;++j)
        if (const auto* t=d.StorageOf(d.m_apTextures[j]))
            tag.input[j]={t->width,t->height,static_cast<uint32_t>(t->img.format)};
    if (indexed) vkCmdDrawIndexed(d.Frame().main,count,1,first,base,0);
    else vkCmdDraw(d.Frame().main,count,1,first,0);
    d.ProfMark(category);
    if (prof.used!=i+2) std::abort();
    return true;
}
} // namespace posttrace
