// API thread, picture run only. Alternate the two eyes and vary the
// sampled draw within the reduced population of nearby patches.
static bool sampleNear(VulkanDevice& d, Word vertices, Word count, const ::grassorder::Plan* plan) {
    static uint64_t next{};
    static unsigned seen{}, attempts{}, visible[2]{};
    const int eye=::mv_eye::current;
    if (eye<0 || eye>1 || attempts>=14 || visible[eye]>=3 || d.m_uiApiFrame<next ||
        !opaqueRoadView(d.m_kApi.vsF) || visible[eye]>visible[1-eye] || ++seen%7!=2) return false;
    ++attempts;
    next=d.m_uiApiFrame+2;
    const bool touched=opaqueReplay(d,vertices,count,plan);
    visible[eye]+=touched;
    std::fprintf(stderr,"DepthView eye=%d visible=%u\n",eye,unsigned(touched));
    return true;
}
