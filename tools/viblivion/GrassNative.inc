// Included beside geometry::dispatch in the private RHI build only.
namespace nativegrass {
using SurveyDevice = VulkanDevice;
using SurveyQuery = Query;
using SurveyVertex = VertexBuffer;
using SurveyIndex = IndexBuffer;
using SurveyBase = BaseTexture;
using SurveyTexture = Texture;
#include "GrassQueries.inc"
#include "GrassBinding.inc"

static bool sameConstants(SurveyDevice& d, const Row& r) {
    return !std::memcmp(r.vs,d.m_kApi.vsF,sizeof(r.vs)) && !std::memcmp(r.ps,d.m_kApi.psF,sizeof(r.ps));
}
#include "GrassFixed.inc"
static bool frozen{};

static Trace* start(VulkanDevice& d) {
    const char* mode = std::getenv("OBNG_GRASS_SURVEY");
    if (!mode) return nullptr;
    if ((mode[0] != '1' && mode[0] != '2') || mode[1] || !d.m_bPreciseOcclusion ||
        d.m_bProfGpu || ::benchgeo::useGrass() || ::benchgeo::useLand()) std::abort();
    int fd = ::open("OBNGGrass.log",O_RDWR|O_CREAT|O_EXCL,0600);
    if (fd < 0 || ftruncate(fd,sizeof(Trace))) std::abort();
    void* memory = mmap(nullptr,sizeof(Trace),PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    close(fd);
    if (memory == MAP_FAILED) std::abort();
    auto* trace = static_cast<Trace*>(memory);
    bool vr = mode[0] == '2';
    initialize(trace->header,2,vr ? 4036 : 1280,vr ? 3376 : 800);
    frozen = std::getenv("OBNG_GRASS_FIXED") != nullptr;
    if (frozen && !fixedgrass::load(trace->header.width,trace->header.height)) std::abort();
    return trace;
}

static void begin(VulkanDevice& d) {
    static Trace* trace = start(d);
    if (!trace) return;
    output = trace;
    using namespace std::chrono;
    next(d.m_uiApiFrame,Wide(duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count()));
}

static void dispatch(VulkanDevice& d, D3DPRIMITIVETYPE type, INT base, U low, U n, U start, U count) {
    auto draw = [&]() {
        geometry::dispatch(d,type,base,low,n,start,count);
        return D3D_OK;
    };
    auto& a = d.m_kApi;
    if (!output || !schedule.take || output->header.errors || type != D3DPT_TRIANGLELIST ||
        base || low || !layout(n,start,count) || a.vp.X || a.vp.Y ||
        a.vp.Width != output->header.width || a.vp.Height != output->header.height ||
        !a.vs || !a.ps || static_cast<VkVertexShaderObj*>(a.vs)->m_kModule.bench != ::benchgeo::Shader::GrassVS ||
        static_cast<VkPixelShaderObj*>(a.ps)->m_kModule.bench != ::benchgeo::Shader::GrassPS) {
        draw();
        return;
    }
    if (a.vbOffset[0] || a.rt[1] || !a.ds || !a.rt[0]) { fail(512); draw(); return; }
    auto* r = binding(a.vb[0],a.ib,n,start,count,a.vbStride[0]);
    if (!r) { draw(); return; }
    std::memcpy(r->vs,a.vsF,sizeof(r->vs));
    std::memcpy(r->ps,a.psF,sizeof(r->ps));
    if (frozen) {
        fixedgrass::replay(d,*r,[&](U first, U total) {
            geometry::dispatch(d,type,base,low,n,first,total);
            return D3D_OK;
        });
        draw();
    } else record(d,*r,draw);
}
} // namespace nativegrass
