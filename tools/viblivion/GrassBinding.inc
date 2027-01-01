// These reviewed, immutable managed resources contain 228 repeated groups.
// Re-read their contents in each sampled frame. Retain the resource until
// the observation ends to rule out address reuse within a frame.
template<class Buffer>
struct BufferSet {
    struct Entry { Buffer* p; U bytes; Wide hash; };
    Entry items[32]{};
    U count{};
    void release() {
        for (U i=0; i<count; ++i) items[i].p->Release();
        count = 0;
    }
    Wide read(Buffer* p, U bytes) {
        for (U i=0; i<count; ++i)
            if (items[i].p == p) return items[i].bytes == bytes ? items[i].hash : 0;
        if (count == 32) return 0;
        void* data{};
        if (p->Lock(0,bytes,&data,D3DLOCK_READONLY) != S_OK) return 0;
        const Wide hash = data ? ::grassbench::fingerprint(data,bytes) : 0;
        if (p->Unlock() != S_OK || !hash) return 0;
        p->AddRef();
        items[count++] = {p,bytes,hash};
        return hash;
    }
};

static BufferSet<SurveyVertex> vertices;
static BufferSet<SurveyIndex> indices;

static void next(Wide frame, Wide stamp) {
    if (frame == schedule.frame) return;
    if (schedule.take) {
        vertices.release();
        indices.release();
        clearMaterials();
    }
    if (used) drain();
    if (schedule.advance(frame,stamp)) ++output->header.frames;
}

static Row* binding(SurveyVertex* vb, SurveyIndex* ib, U n, U start, U count, U stride) {
    auto& h = output->header;
    if (!room(h,used)) { fail(64); return nullptr; }
    D3DVERTEXBUFFER_DESC v{};
    D3DINDEXBUFFER_DESC i{};
    const U indexBytes = (n == vertices10 ? 10u : 20u)*228*6;
    if (!vb || !ib || stride != 52 || !layout(n,start,count) ||
        vb->GetDesc(&v) != S_OK || ib->GetDesc(&i) != S_OK || i.Format != D3DFMT_INDEX16 ||
        v.Size != n*stride || i.Size != indexBytes) { fail(128); return nullptr; }
    Row& r = output->rows[h.written];
    r.vb = vertices.read(vb,v.Size);
    r.ib = indices.read(ib,i.Size);
    if (!r.vb || !r.ib) { fail(256); return nullptr; }
    r.width = h.width;
    r.height = h.height;
    r.vertices = n;
    r.first = start;
    r.triangles = count;
    r.stride = stride;
    r.primitive = U(D3DPT_TRIANGLELIST);
    r.tag = grass;
    return &r;
}
