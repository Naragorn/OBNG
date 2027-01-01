// Private Classic observer only. The caller has verified the Steam EXE,
// main-loop call, OBVR_HARNESS and the observer opt-in.
namespace classicgrass {
using SurveyDevice = IDirect3DDevice9;
using SurveyQuery = IDirect3DQuery9;
using SurveyVertex = IDirect3DVertexBuffer9;
using SurveyIndex = IDirect3DIndexBuffer9;
using SurveyBase = IDirect3DBaseTexture9;
using SurveyTexture = IDirect3DTexture9;
#include "GrassQueries.inc"
#include "GrassBinding.inc"

template<class T> struct Ref {
    T* p{};
    ~Ref() { if (p) p->Release(); }
};

using Call = HRESULT(__stdcall*)(SurveyDevice*,D3DPRIMITIVETYPE,INT,UINT,UINT,UINT,UINT);
static Call original;
static SurveyDevice* owner;

template<class Program>
bool shader(Program* p, U bytes, U expected) {
    UINT n{};
    if (!p || p->GetFunction(nullptr,&n) != S_OK || n != bytes || n > 2248) return false;
    unsigned char data[2248];
    if (p->GetFunction(data,&n) != S_OK || n != bytes) return false;
    U h = 2166136261u;
    for (U i=0; i<n; ++i) h = (h^data[i])*16777619u;
    return h == expected;
}

static Row* match(SurveyDevice& d, U n, U start, U count) {
    Ref<IDirect3DVertexShader9> vs;
    Ref<IDirect3DPixelShader9> ps;
    D3DVIEWPORT9 vp{};
    if (d.GetViewport(&vp) != S_OK || vp.Width != output->header.width || vp.Height != output->header.height ||
        vp.X || vp.Y || d.GetVertexShader(&vs.p) != S_OK || !shader(vs.p,2248,0x63fe1fdc) ||
        d.GetPixelShader(&ps.p) != S_OK || !shader(ps.p,652,0xf0aa0186)) return nullptr;
    Ref<SurveyVertex> vb;
    Ref<SurveyIndex> ib;
    UINT offset{}, stride{};
    if (d.GetStreamSource(0,&vb.p,&offset,&stride) != S_OK || offset ||
        d.GetIndices(&ib.p) != S_OK) { fail(512); return nullptr; }
    auto* r = binding(vb.p,ib.p,n,start,count,stride);
    if (!r) return nullptr;
    if (d.GetVertexShaderConstantF(0,r->vs[0],248) != S_OK ||
        d.GetPixelShaderConstantF(0,r->ps[0],14) != S_OK) { fail(1024); return nullptr; }
    return r;
}

#ifdef OBNG_FRAME_FIXED
static bool sameConstants(SurveyDevice& d, const Row& r) {
    Row check{};
    return d.GetVertexShaderConstantF(0,check.vs[0],248) == S_OK &&
           d.GetPixelShaderConstantF(0,check.ps[0],14) == S_OK &&
           !std::memcmp(r.vs,check.vs,sizeof(r.vs)) && !std::memcmp(r.ps,check.ps,sizeof(r.ps));
}
#include "GrassFixed.inc"
#endif

static HRESULT __stdcall observe(SurveyDevice* d, D3DPRIMITIVETYPE type, INT base, UINT low, UINT n,
                                 UINT start, UINT count) {
    auto draw = [&]() { return original(d,type,base,low,n,start,count); };
    if (d == owner && schedule.take && !output->header.errors && type == D3DPT_TRIANGLELIST &&
        !base && !low && layout(n,start,count)) {
        if (auto* r = match(*d,n,start,count)) {
#ifdef OBNG_FRAME_FIXED
            classicgrass::fixedgrass::replay(*d,*r,[&](U first, U total) {
                return original(d,type,base,low,n,first,total);
            });
#else
            return record(*d,*r,draw);
#endif
        }
    }
    return draw();
}

static bool open() {
    char value[8]{};
    if (GetEnvironmentVariableA("OBNG_GRASS_SURVEY",value,sizeof(value)) != 1 ||
        (value[0] != '1' && value[0] != '2')) return false;
    HANDLE file = CreateFileA("OBNGGrass.log",GENERIC_WRITE|GENERIC_READ,FILE_SHARE_READ,
                              nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    HANDLE mapping = CreateFileMappingA(file,nullptr,PAGE_READWRITE,0,sizeof(Trace),nullptr);
    CloseHandle(file);
    if (!mapping) return false;
    output = static_cast<Trace*>(MapViewOfFile(mapping,FILE_MAP_WRITE,0,0,sizeof(Trace)));
    CloseHandle(mapping);
    if (!output) return false;
    bool vr = value[0] == '2';
    initialize(output->header,1,vr ? 4036 : 1280,vr ? 3376 : 800);
#ifdef OBNG_FRAME_FIXED
    return fixedgrass::load(output->header.width,output->header.height);
#else
    return true;
#endif
}

static void begin(Wide frame, Wide tick) {
    // Same device as GpuPassTimer.cpp. Global at 0x007C7A49 / 0x007C7D01,
    // device at 0x007627DE / OBVR GameAddresses.h, D3D9 vtable method 82.
    U renderer = *reinterpret_cast<const volatile U*>(0x00B3F928);
    auto* d = renderer ? *reinterpret_cast<SurveyDevice* const volatile*>(renderer+0x280) : nullptr;
    if (!d || output->header.errors) return;
    auto* slot = *reinterpret_cast<Call**>(d)+82;
    if (!owner) {
        original = *slot;
        const Call fn = &observe;
        if (!original || original == fn || !SafeWrite(reinterpret_cast<UInt32>(slot),&fn,sizeof(fn))) {
            fail(2048);
            return;
        }
        owner = d;
    }
    if (d != owner || *slot != &observe) { fail(4096); return; }
    next(frame,tick*100);
}
} // namespace classicgrass
