// Included inside rhi::vk in VkFront.cpp.
namespace geometry {
using namespace ::benchgeo;

struct Counts {
    unsigned long long considered{}, changed{}, empty{}, input{}, removed{};
    void track(Word before, Word after) {
        ++considered;
        input += before;
        if (before == after) return;
        ++changed;
        empty += !after;
        removed += before - after;
    }
    void report(const char* label) const {
        fprintf(stderr, "Geometry %s draws=%llu changed=%llu empty=%llu faces=%llu removed=%llu\n",
                label, considered, changed, empty, input, removed);
    }
};
struct Totals {
    Counts retail, fused, blades;
    ~Totals() {
        retail.report("layer");
        fused.report("fused");
        blades.report("grass");
    }
};
static Totals totals;

static bool declaration(const VkVertexDeclObj& decl, bool terrain) {
    // All attributes must come from the same unshifted interleaved buffer.
    static const D3DVERTEXELEMENT9 mesh[] = {
        {0,0,2,0,0,0}, {0,12,2,0,3,0}, {0,24,3,0,10,0}, {0,40,1,0,5,0},
        {0,48,2,0,6,0}, {0,60,2,0,7,0}, {0,72,3,0,5,1}, {0,88,3,0,5,2}, D3DDECL_END()
    };
    static const D3DVERTEXELEMENT9 field[] = {
        {0,0,2,0,0,0}, {0,12,2,0,3,0}, {0,24,3,0,10,0}, {0,40,1,0,5,0}, {0,48,0,0,5,1}, D3DDECL_END()
    };
    const auto& elements = decl.m_kElements;
    const auto bytes = terrain ? sizeof mesh : sizeof field;
    return elements.size()*sizeof(D3DVERTEXELEMENT9) == bytes &&
           !std::memcmp(elements.data(), terrain ? mesh : field, bytes);
}

static bool overlay(const DWORD* rs) {
    return !rs[D3DRS_ZWRITEENABLE] && !rs[D3DRS_STENCILENABLE] && !rs[D3DRS_ALPHATESTENABLE] &&
           rs[D3DRS_ALPHABLENDENABLE] && rs[D3DRS_SRCBLEND] == D3DBLEND_SRCALPHA &&
           rs[D3DRS_DESTBLEND] == D3DBLEND_INVSRCALPHA && rs[D3DRS_BLENDOP] == D3DBLENDOP_ADD &&
           rs[D3DRS_COLORWRITEENABLE] == 7 && rs[D3DRS_FILLMODE] == D3DFILL_SOLID &&
           rs[D3DRS_SHADEMODE] == D3DSHADE_GOURAUD && !rs[D3DRS_FOGENABLE];
}

void drawList(VulkanDevice& device, const void* data, Word n);

struct Plan {
    Word start, count;
    const Selection* selection;
    bool fused;
};

static Plan filter(VulkanDevice::ApiState& a, D3DPRIMITIVETYPE type, INT base, Word minimum,
                   Word vertices, Word start, Word count) {
    const Plan keep{start, count, nullptr, false};
    const bool terrain = vertices == land::kVertices;
    if (terrain ? (count != land::kStrip || type != D3DPT_TRIANGLESTRIP || !useLand())
                : (!grass::Layout(vertices).vertices || type != D3DPT_TRIANGLELIST || !useGrass())) return keep;
    if (minimum || start || base || !a.vb[0] || !a.ib || !a.decl || !a.vs || !a.ps ||
        a.vbOffset[0] || a.ib->m_eFormat != D3DFMT_INDEX16 || a.vb[0]->m_bLocked || a.ib->m_bLocked ||
        a.vbStride[0] != (terrain ? kLandStride : kGrassStride) || a.rt[1]) return keep;
    auto& vb = a.vb[0]->bench;
    auto& ib = a.ib->bench;
    const auto& vs = static_cast<VkVertexShaderObj*>(a.vs)->m_kModule;
    const auto& ps = static_cast<VkPixelShaderObj*>(a.ps)->m_kModule;
    const auto& decl = *static_cast<VkVertexDeclObj*>(a.decl);
    if (terrain) {
        const auto mask = channels(vs.bench, ps.bench, ps.layers, a.psF);
        if (!mask || !vb.terrain || !ib.strip || !overlay(a.rs) || !declaration(decl, true)) return keep;
        const auto* set = vb.terrain->select(*ib.strip, mask);
        if (!set) return keep;
        const bool fused = ps.bench == Shader::FusedPS;
        (fused ? totals.fused : totals.retail).track(land::kFaces, set->count);
        if (set->count == land::kFaces) return keep;
        return {0, set->count, set, fused};
    }
    if (vs.bench != Shader::GrassVS || ps.bench != Shader::GrassPS ||
        ib.groups != vertices || a.vb[0]->m_uiLength != vertices*kGrassStride || !vb.radius ||
        !a.rs[D3DRS_ALPHATESTENABLE] || a.rs[D3DRS_ALPHAFUNC] != D3DCMP_GREATER ||
        a.rs[D3DRS_STENCILENABLE] || !declaration(decl, false)) return keep;
    auto shape = grass::Layout(vertices);
    shape.extent = vb.radius;
    const auto r = grass::Plan({start, count}, shape, a.vsF);
    totals.blades.track(count, r.count);
    return {r.start, r.count, nullptr, false};
}

static void submit(VulkanDevice& device, const Plan& plan, D3DPRIMITIVETYPE type, INT base,
                   Word minimum, Word vertices) {
    if (!plan.count) return;
    auto* d = &device;
    const auto n = plan.count, start = plan.start;
    if (plan.selection) {
        device.EmitData(plan.selection->faces, n*sizeof(land::Triangle),
                        [d,n](const void* data) { drawList(*d, data, n); });
    } else {
        device.Emit([=]() { d->W_DrawIndexedPrimitive(type, base, minimum, vertices, start, n); });
    }
}
#include "GeometryProof.inc"

static void dispatch(VulkanDevice& d, D3DPRIMITIVETYPE type, INT base, Word minimum,
                     Word vertices, Word start, Word count) {
    auto result = filter(d.m_kApi, type, base, minimum, vertices, start, count);
    if (result.count != count && proofEnabled() &&
        compare(d, result, type, base, minimum, vertices, start, count)) return;
    submit(d, result, type, base, minimum, vertices);
}
} // namespace geometry
