#include "MvCapture.h"
namespace rhi::vk::mv {
bool recording(const VulkanDevice& d) { return active(d); }

void cancel(VulkanDevice& d) {
    if (active(d)) d.mvContext->flush(d,false);
}

void event(VulkanDevice& d, const char* name) {
    auto* c = d.mvContext;
    if (!c || d.m_bProfile || d.m_bTracing) return;
    if (!strcmp(name,"mv.left")) {
        cancel(d);
        d.EndRendering();
        if (d.m_kActiveQueries.empty()) c->recording = true;
        return;
    }
    if (!c->recording) return;
    if (!strcmp(name,"post")) {
        d.EndRendering();
        if (!c->recording) return;
        if (c->list->right) c->flush(d,true);
        else c->list->leftEnd = c->list->ops;
    } else if (!strcmp(name,"mv.right")) {
        d.EndRendering();
        if (!c->recording) return;
        if (!c->list->leftEnd || c->list->right) cancel(d);
        else c->list->right = c->list->ops;
    }
}

static Sequence* space(VulkanDevice& d, bool ok = true) {
    if (!active(d)) return nullptr;
    auto* list = d.mvContext->list.get();
    if (ok && list->ops < maxOps) return list;
    cancel(d);
    return nullptr;
}

bool begin(VulkanDevice& d, const VkRenderingInfo& info) {
    auto* seq = space(d,info.colorAttachmentCount == 1 && info.pColorAttachments[0].imageView &&
                      !info.viewMask && info.layerCount == 1 && !info.pNext);
    if (!seq) return false;
    auto& p = seq->add(Op::open).pass;
    p = {};
    p.rect = info.renderArea;
    p.color = Image::from(d.m_apRT[0]->m_pStorage->img);
    p.c = info.pColorAttachments[0];
    if (info.pDepthAttachment) {
        p.depth = Image::from(d.m_pDS->m_pStorage->img);
        p.z = *info.pDepthAttachment;
    }
    if ((p.stencil = info.pStencilAttachment != nullptr)) p.s = *info.pStencilAttachment;
    return true;
}

bool end(VulkanDevice& d) {
    auto* seq = space(d);
    if (!seq) return false;
    seq->add(Op::close);
    return true;
}

bool barrier(VulkanDevice& d, const GpuImage& image, const VkImageMemoryBarrier2& barrier) {
    auto* seq = space(d);
    if (!seq) return false;
    auto& op = seq->add(Op::transition);
    op.barrier = barrier;
    op.pass.color = Image::from(image);
    return true;
}

bool query(VulkanDevice& d, VkQueryPool pool, uint32_t slot, bool open, VkQueryControlFlags flags) {
    auto* seq = space(d);
    if (!seq) return false;
    auto& op = seq->add(open ? Op::beginQuery : Op::endQuery);
    op.pool = pool;
    op.slot = slot;
    op.flags = flags;
    return true;
}

bool blit(VulkanDevice& d, const GpuImage& from, VkImageLayout src, const GpuImage& to,
          VkImageLayout dst, const VkImageBlit& b, VkFilter filter) {
    auto* seq = space(d);
    if (!seq) return false;
    auto& op = seq->add(Op::stretch);
    op.pass.color = Image::from(from);
    op.pass.depth = Image::from(to);
    op.src = src;
    op.dst = dst;
    op.region = b;
    op.filter = filter;
    return true;
}

bool draw(VulkanDevice& d, const ShaderModule& vs, const ShaderModule& ps, const PipelineKey& key,
          bool indexed, uint32_t count, uint32_t first, int32_t base) {
    if (!active(d)) return false;
    auto& seq = *d.mvContext->list;
    if (!seq.ops || !d.m_bInRendering) {
        cancel(d);
        return false;
    }
    auto& dest = seq.items[seq.draws++];
    dest.pipe = d.m_hBoundPipeline;
    dest.key = key;
    dest.key.vs = key.noClip ? vs.mvNoClip : vs.mvModule;
    dest.key.ps = key.ps == ps.module ? ps.mvModule : VK_NULL_HANDLE;
    dest.dynamic = d.m_kDyn;
    dest.set = d.mvBoundSet;
    memcpy(dest.offsets,d.m_auiBoundUboOffsets,sizeof(dest.offsets));
    const auto& slot = d.Frame();
    const auto buffer = d.m_hBoundUboBuffer;
    dest.ring = slot.ring.buffer == buffer ? slot.ring.mapped : nullptr;
    if (!dest.ring && !slot.overflow.empty() && slot.overflow.back().buffer == buffer)
        dest.ring = slot.overflow.back().mapped;
    dest.psCount = ps.info.floatConstCount;
    dest.psInputs = ps.mvInputs;
    dest.header = ps.info.usesIntConsts || ps.info.usesBoolConsts;
    dest.fixed = ps.ff != 0;
    dest.mask = (ps.info.samplerMask & 0xffffu) | ((vs.info.samplerMask & 15u) << 16);
    dest.count = count;
    dest.first = first;
    dest.base = base;
    for (uint32_t bits = dest.mask; bits; bits &= bits-1) {
        unsigned i = __builtin_ctz(bits);
        dest.images[i] = d.m_akPushed[i];
    }
    for (uint32_t bits = key.bindingMask; bits; bits &= bits-1) {
        unsigned i = __builtin_ctz(bits);
        dest.vb[i] = d.m_ahBoundVB[i];
        dest.offset[i] = d.m_auiBoundVBOff[i];
        dest.stride[i] = d.m_auiBoundVBStride[i];
    }
    dest.ib = indexed ? d.m_hBoundIB : VK_NULL_HANDLE;
    dest.indexOffset = d.m_uiBoundIBOff;
    dest.indexType = d.m_eBoundIBType;
    if (seq.draws == maxDraws) cancel(d);
    return true;
}
} // namespace rhi::vk::mv
