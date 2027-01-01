// Included in the private D3D9 and native API adapters. Never in an FPS build.
using namespace ::grassbench;
static Trace* output;
static Schedule schedule;
static constexpr D3DRENDERSTATETYPE states[] = {
    D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_ZFUNC, D3DRS_ALPHATESTENABLE,
    D3DRS_ALPHAFUNC, D3DRS_ALPHAREF, D3DRS_ALPHABLENDENABLE, D3DRS_CULLMODE,
    D3DRS_SRCBLEND, D3DRS_DESTBLEND, D3DRS_BLENDOP, D3DRS_COLORWRITEENABLE,
    D3DRS_STENCILENABLE, D3DRS_SCISSORTESTENABLE, D3DRS_DEPTHBIAS, D3DRS_SLOPESCALEDEPTHBIAS
};

struct Request {
    SurveyQuery* q[5]{};
    Row* row{};
};
static Request requests[maxBatch];
static U head, used;

static void fail(U reason) { output->header.errors |= reason; }

static void drain() {
    auto& h = output->header;
    while (used && !h.errors) {
        auto& next = requests[head];
        for (U i=0; i<5; ++i) {
            DWORD result{};
            auto hr = next.q[i]->GetData(&result,sizeof(result),0);
            if (hr == S_FALSE) return;
            if (hr != S_OK || result == 0xffffffffu) { fail(1); return; }
            if (i == 4) next.row->live = result;
            else next.row->samples[i] = result;
        }
        next.row->ready = 1;
        head = (head+1)%maxBatch;
        --used;
        ++h.complete;
        h.pending = used;
    }
}

static bool metadata(SurveyDevice& d, Row& row) {
    for (U i=0; i<16; ++i) {
        DWORD value{};
        if (d.GetRenderState(states[i],&value) != S_OK) return false;
        row.states[i] = value;
    }
    for (U s=0; s<4; ++s) {
        SurveyBase* base{};
        if (d.GetTexture(s,&base) != S_OK) return false;
        if (!base) continue;
        auto& t = row.textures[s];
        const auto type = base->GetType();
        if (type == D3DRTYPE_TEXTURE) {
            D3DSURFACE_DESC info{};
            if (static_cast<SurveyTexture*>(base)->GetLevelDesc(0,&info) != S_OK) {
                base->Release();
                return false;
            }
            t[0] = info.Width;
            t[1] = info.Height;
            t[2] = U(info.Format);
        } else t[2] = U(type);
        t[3] = base->GetLevelCount();
        base->Release();
        DWORD v[12]{};
        for (U i=1; i<=11; ++i)
            if (i != 3 && i != 4 && d.GetSamplerState(s,D3DSAMPLERSTATETYPE(i),v+i) != S_OK) return false;
        t[4] = v[5] | (v[6]<<8) | (v[7]<<16) | (v[10]<<24);
        t[5] = v[9];
        t[6] = v[8];
        t[7] = v[1] | (v[2]<<8) | (v[11]<<16);
    }
    return true;
}

template<class Draw>
static HRESULT record(SurveyDevice& d, Row& r, const Draw& draw) {
    auto& h = output->header;
    auto& item = requests[(head+used)%maxBatch];
    auto& rs = r.states;
    // The alpha-only and depth-only controls disable one test at a time.
    // The last measured call is the real draw, including its depth writes.
    if (!metadata(d,r) || !rs[0] || !rs[3] || rs[12]) {
        fail(2);
        return draw();
    }
    for (auto& q : item.q) {
        if (!q && (d.CreateQuery(D3DQUERYTYPE_OCCLUSION,&q) != S_OK || !q)) {
            fail(4);
            return draw();
        }
    }
    item.row = &r;
    r.stamp = schedule.stamp;
    r.frame = schedule.frame;
    r.sequence = ++h.written;
    auto set = [&](U index, DWORD value) {
        if (d.SetRenderState(states[index],value) != S_OK) fail(8);
    };
    auto issue = [&](U i) {
        if (item.q[i]->Issue(D3DISSUE_BEGIN) != S_OK) fail(16);
        const auto hr = draw();
        if (hr != S_OK || item.q[i]->Issue(D3DISSUE_END) != S_OK) fail(32);
        return hr;
    };
    set(11,0);
    set(1,0);
    for (U i=0; i<4 && !h.errors; ++i) {
        set(2,(i & 2) ? rs[2] : U(D3DCMP_ALWAYS));
        set(3,(i & 1) ? rs[3] : 0);
        if (!h.errors) issue(i);
    }
    set(3,rs[3]);
    set(2,rs[2]);
    set(1,rs[1]);
    set(11,rs[11]);
    if (h.errors) return draw();
    auto hr = issue(4);
    ++h.issues;
    h.pending = ++used;
    return hr;
}
