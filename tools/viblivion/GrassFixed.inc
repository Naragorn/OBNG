// No scene writes. Replay one frozen distribution per sampled frame using
// both camera types. Supply the actual live VB and IB only after checking
// their full fingerprints, layout and indexing. Never change those buffers.
namespace fixedgrass {
struct Packet {
    Header header;
    Row rows[maxBatch];
    Wide last{}, seen[maxBatch]{};
    U group{};
};
static Packet packet;

static bool load(U width, U height) {
    auto* f = std::fopen("OBNGFixed.bin","rb");
    if (!f) return false;
    auto& h = packet.header;
    bool ok = std::fread(&h,sizeof(h),1,f)==1 && ::grassbench::packetHeader(h,width,height) &&
              std::fread(packet.rows,sizeof(Row),h.written,f)==h.written &&
              std::fgetc(f)==EOF && !std::ferror(f);
    if (std::fclose(f) || !ok) return false;
    for (U i=0; i<h.written; ++i)
        if (!::grassbench::packetRow(h,packet.rows[i],i)) return false;
    return true;
}

static bool apply(SurveyDevice& d, const Row& r) {
    return d.SetVertexShaderConstantF(0,r.vs[0],248) == S_OK &&
           d.SetPixelShaderConstantF(0,r.ps[0],14) == S_OK;
}

static bool restored(SurveyDevice& d, const Row& original) {
    Row check{};
    return metadata(d,check) && !std::memcmp(original.states,check.states,sizeof(check.states)) &&
           !std::memcmp(original.textures,check.textures,sizeof(check.textures)) &&
           sameConstants(d,original);
}

template<class Draw>
static void replay(SurveyDevice& d, const Row& original, const Draw& draw) {
    // The survey script settles facing north. Exclude the earlier cell.
    if (!::grassbench::atRoad(original)) return;
    if (packet.last != schedule.frame) {
        packet.group = packet.last ? 1-packet.group : 0;
        packet.last = schedule.frame;
    }
    auto& h = output->header;
    bool changed = false;
    Row saved = original;
    if (!metadata(d,saved)) { fail(8192); return; }
    for (U i=0; i<packet.header.written && !h.errors; ++i) {
        const auto& src = packet.rows[i];
        if (packet.seen[i] == schedule.frame || (src.replay-1)/2 != packet.group ||
            !::grassbench::compatible(src,saved)) continue;
        if (!room(h,used)) { fail(64); break; }
        packet.seen[i] = schedule.frame;
        auto& dst = output->rows[h.written];
        dst = src;
        dst.replay = i+1;
        changed = true;
        if (!apply(d,dst) || !sameConstants(d,dst)) { fail(16384); break; }
        auto submit = [&]() { return draw(dst.first,dst.triangles); };
        record(d,dst,submit);
    }
    if (changed && (!apply(d,saved) || !restored(d,saved))) fail(32768);
}
} // namespace fixedgrass
