#include "GeometryBuffers.h"
#include "GeometryTag.h"
#include <cassert>
#include <limits>
#include <vector>

using namespace benchgeo;

static void terrain() {
    std::vector<land::Index> strip;
    for (Word y = 0; y != 16; ++y) {
        if (y) {
            strip.push_back(strip.back());
            strip.push_back(y*17);
        }
        for (Word x = 0; x != 17; ++x) {
            strip.push_back(y*17+x);
            strip.push_back(y*17+x+17);
        }
    }
    strip.resize(land::kStrip+2, 288);
    std::vector<float> packed(26*289);
    packed[18] = 1;
    packed[26*288+25] = 0.125f;
    Buffer vb, ib;
    auto upload = [&] {
        vb.upload(false, reinterpret_cast<Byte*>(packed.data()), packed.size()*4, true, true, false);
        assert(vb.terrain);
    };
    auto bind = [&] {
        ib.upload(true, reinterpret_cast<Byte*>(strip.data()), strip.size()*2, true, true, false);
        assert(ib.strip);
    };
    upload();
    bind();
    auto& t = *vb.terrain;
    assert(!t.select(*ib.strip, 0));
    for (int repeat = 0; repeat < 2; ++repeat) {
        for (Word m = 1; m < 256; ++m) {
            const auto* set = t.select(*ib.strip, Mask(m));
            assert(set && set->count == Word(!!(m&1) + !!(m&128)));
            if (m&1) assert(set->faces[0].a == 0);
            if (m&128) assert(set->faces[set->count-1].c == 288);
        }
    }
    strip.front() = 289;
    bind();
    assert(!t.select(*ib.strip, 129));
    strip.front() = 0;
    bind();
    assert(t.select(*ib.strip, 129)->count == 2);
    packed[18] = std::numeric_limits<float>::quiet_NaN();
    upload();
    assert(!vb.terrain->select(*ib.strip, 129));
    vb.upload(false, nullptr, packed.size()*4, false, true, false);
    assert(!vb.terrain);
}

static void field(Word per, Word triangles) {
    Word vertices = per * grass::kCapacity;
    std::vector<float> packed(13*vertices);
    std::vector<land::Index> idx(3*triangles*grass::kCapacity);
    for (Word i = 0; i < vertices; ++i) {
        packed[i*13] = 3;
        packed[i*13+1] = 4;
        packed[i*13+2] = -1;
        packed[i*13+9] = 1;
        packed[i*13+12] = float(i/per);
    }
    for (Word i = 0; i < idx.size(); ++i) idx[i] = (i/(3*triangles))*per + i%per;
    Buffer vb, ib;
    auto upload = [&](bool enabled, bool full) {
        vb.upload(false, reinterpret_cast<Byte*>(packed.data()), packed.size()*4, full, false, enabled);
        ib.upload(true, reinterpret_cast<Byte*>(idx.data()), idx.size()*2, full, false, enabled);
    };
    upload(true, true);
    assert(vb.radius == 11 && ib.groups == vertices);
    upload(false, true);
    assert(!vb.radius && !ib.groups);
    upload(true, false);
    assert(!vb.radius && !ib.groups);
    idx.back() = 0;
    packed.back() = 0.5f;
    upload(true, true);
    assert(!vb.radius && !ib.groups);
    packed.back() = 227;
    packed[9] = 1.01f;
    upload(true, true);
    assert(!vb.radius);
}

struct Mock {
    int CreatePixelShader(const int* code, unsigned* result) {
        assert(pending().code == code);
        *result = pending().mask;
        return -1;
    }
};

// Exercise the actual command-stream adapter without GPU allocation.
namespace worker {
using VkBuffer = unsigned;
using VkDeviceSize = std::uint64_t;
enum { D3DPT_TRIANGLELIST, D3DPT_TRIANGLESTRIP, VK_INDEX_TYPE_UINT16, VK_NULL_HANDLE = 0 };
static VkBuffer s_hIB;
static VkDeviceSize s_uiIBOffset;
static unsigned s_eIBType;

struct VulkanDevice {
    bool space{};
    int strips{}, lists{};
    Byte memory[12]{};

    bool RingAlloc(std::size_t n, unsigned alignment, VkBuffer& buffer, VkDeviceSize& offset, Byte*& mapped) {
        assert(n == sizeof memory && alignment == 16);
        if (!space) return false;
        buffer = 42;
        offset = 32;
        mapped = memory;
        return true;
    }
    void W_DrawIndexedPrimitive(int type, int base, unsigned first, unsigned vertices, unsigned start, unsigned count) {
        assert(type == D3DPT_TRIANGLESTRIP && !base && !first && !start);
        assert(vertices == land::kVertices && count == land::kStrip);
        ++strips;
    }
    void DoDraw(int type, unsigned n, unsigned first, int base, bool indexed, int, int, int) {
        assert(type == D3DPT_TRIANGLELIST && n == 6 && !first && !base && indexed);
        assert(s_hIB == 42 && s_uiIBOffset == 32 && s_eIBType == VK_INDEX_TYPE_UINT16);
        ++lists;
    }
};

#include "GeometryDraw.inc"

static void fallback() {
    VulkanDevice d;
    land::Triangle indices[]{{0,17,1}, {1,17,18}};
    geometry::drawList(d, indices, 2);
    assert(d.strips == 1 && !d.lists);
    d.space = true;
    geometry::drawList(d, indices, 2);
    assert(d.strips == 1 && d.lists == 1 && !std::memcmp(indices, d.memory, sizeof indices));
}
} // namespace worker

int main() {
    worker::fallback();
    terrain();
    field(30, 10);
    field(40, 20);
    grass::Register c[5]{};
    c[4][3] = 1;
    assert(channels(Shader::LayerVS, Shader::LayerPS, 1, c) == 128);
    c[3][0] = 1;
    assert(!channels(Shader::LayerVS, Shader::LayerPS, 1, c));
    assert(!channels(Shader::LayerVS, Shader::FusedPS, 1, c));
    assert(channels(Shader::FusedVS, Shader::FusedPS, 9, c) == 9);
    assert(!channels(Shader::FusedVS, Shader::FusedPS, 0, c));
    Byte code[2248]{};
    assert(program(true, code, 652) == Shader::Other);
    assert(program(false, code, sizeof code) == Shader::Other);
    Mock mock;
    int dummy{};
    unsigned mask{};
    assert(create(&mock, &dummy, &mask, 7, false) == -1 && mask == 7 && !pending().code);
    create(&mock, &dummy, &mask, 7, true);
    assert(!mask && !pending().code);
    create(&mock, &dummy, &mask, 256, false);
    assert(!mask && !pending().code);
}
