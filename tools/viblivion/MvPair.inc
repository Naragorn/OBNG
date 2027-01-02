#include "MvCapture.h"
namespace rhi::vk::mv {

bool Draw::same(const Draw& b) const {
    if (count != b.count || first != b.first || base != b.base || ib != b.ib ||
        (ib && (indexOffset != b.indexOffset || indexType != b.indexType)) ||
        mask != b.mask || memcmp(&key,&b.key,sizeof(key)) ||
        memcmp(&dynamic,&b.dynamic,sizeof(dynamic))) return false;
    for (uint32_t bits = key.bindingMask; bits; bits &= bits-1) {
        const unsigned i = __builtin_ctz(bits);
        if (vb[i] != b.vb[i] || offset[i] != b.offset[i] || stride[i] != b.stride[i]) return false;
    }
    for (uint32_t bits = mask; bits; bits &= bits-1) {
        const unsigned i = __builtin_ctz(bits);
        if (images[i].view != b.images[i].view || images[i].sampler != b.images[i].sampler ||
            images[i].layout != b.images[i].layout) return false;
    }
    return true;
}

bool Draw::sameFragment(const Draw& b) const {
    if (!ring || !b.ring || psCount > 224 || psCount != b.psCount || header != b.header || fixed != b.fixed)
        return false;
    const auto aPS = ring + offsets[1], bPS = b.ring + b.offsets[1];
    if (header && memcmp(aPS,bPS,kConstHeaderBytes)) return false;
    if (psInputs == UINT64_MAX || psCount > 64) {
        if (memcmp(aPS+kConstHeaderBytes,bPS+kConstHeaderBytes,psCount*16)) return false;
    } else for (auto mask = psInputs; mask; mask &= mask-1) {
        const unsigned n = __builtin_ctzll(mask);
        const unsigned off = kConstHeaderBytes+n*16;
        if (n >= psCount || memcmp(aPS+off,bPS+off,16)) return false;
    }
    if (fixed && memcmp(ring+offsets[3],b.ring+b.offsets[3],sizeof(FFStateBlock))) return false;
    const auto aRS = ring + offsets[2], bRS = b.ring + b.offsets[2];
    constexpr auto bump = offsetof(RenderStateBlock,bumpEnvMat);
    return !memcmp(aRS,bRS,offsetof(RenderStateBlock,clipPlanes)) &&
           !memcmp(aRS+bump,bRS+bump,sizeof(RenderStateBlock)-bump);
}

static bool sameTarget(const Pass& a, const Pass& b) {
    return a.full() && b.full() && a.c.imageView == b.c.imageView && a.z.imageView == b.z.imageView &&
           a.stencil == b.stencil;
}

static bool sameClear(const Pass& a, const Pass& b) {
    return sameTarget(a,b) && a.clear() && b.clear() &&
           !memcmp(&a.c.clearValue,&b.c.clearValue,sizeof(VkClearValue)) &&
           a.z.clearValue.depthStencil.depth == b.z.clearValue.depthStencil.depth &&
           (!a.stencil || a.s.clearValue.depthStencil.stencil == b.s.clearValue.depthStencil.stencil);
}

// Begin at the first whole-target clear. Only move sampled-image transitions
// before it if every intervening pass uses exactly the same two attachments.
static bool range(const Sequence& s, unsigned index, unsigned end, Range& out, bool extend) {
    while (index < end && s.commands[index].type == Op::transition) ++index;
    if (index >= end || s.commands[index].type != Op::open) return false;
    const auto& first = s.commands[index];
    if (!first.pass.full() || !first.pass.clear()) return false;
    out = {index,0,first.at,first.at};
    for (unsigned i = index+1; i < end; ++i) {
        const auto& o = s.commands[i];
        if (o.type == Op::close) {
            out.last = o.at;
            out.limit = i+1;
            if (!extend) break;
        } else if (o.type == Op::transition) {
            if (o.barrier.newLayout != VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL ||
                o.barrier.image == first.pass.color.image || o.barrier.image == first.pass.depth.image) break;
        } else if (o.type != Op::open || !o.pass.keep() || !sameTarget(first.pass,o.pass)) break;
    }
    return out.first < out.last;
}

struct Inputs {
    VkImageView table[maxViews]{};
    bool track(VkImageView view, bool append) {
        if (!view) return true;
        const auto hash = (uint64_t(view) >> 4) * 11400714819323198485ull;
        for (unsigned j = 0; j < maxViews; ++j) {
            auto& at = table[((hash >> 32) + j) % maxViews];
            if (at == view) return append;
            if (!at) {
                if (append) at = view;
                return true;
            }
        }
        return false;
    }
    bool stable(const Draw& draw) {
        for (uint32_t bits = draw.mask; bits; bits &= bits-1)
            if (!track(draw.images[__builtin_ctz(bits)].view,false)) return false;
        return true;
    }
};

// A texture can have the same handle in both eyes but be rewritten between
// them (notably reflections). Never move a right-eye read across such a write.
static bool independent(const Sequence& s, unsigned from, unsigned to, const Pass& target, Inputs& inputs) {
    for (unsigned i = from; i < to; ++i) {
        const auto& o = s.commands[i];
        if (o.type == Op::open) {
            if (o.pass.color.image == target.color.image && !sameTarget(o.pass,target)) return false;
            if (!inputs.track(o.pass.color.sample,true) || !inputs.track(o.pass.depth.sample,true)) return false;
        } else if (o.type == Op::stretch) {
            if (o.pass.depth.image == target.color.image || o.pass.depth.image == target.depth.image ||
                !inputs.track(o.pass.depth.sample,true)) return false;
        } else if (o.type == Op::transition) {
            if (!inputs.track(o.pass.color.sample,true)) return false;
        }
    }
    return true;
}

bool Plan::choose(Sequence& s) {
    if (!s.leftEnd || !s.right || s.right < s.leftEnd || s.ops <= s.right ||
        !range(s,0,s.leftEnd,left,true) || !range(s,s.right,s.ops,right,false)) return false;
    target = s.commands[left.start].pass;
    if (!sameClear(target,s.commands[right.start].pass)) return false;
    Inputs inputs;
    if (!independent(s,left.limit,right.start,target,inputs)) return false;
    for (uint32_t i = right.first; i < right.last; ++i)
        if (!inputs.stable(s.items[i])) return false;
    return true;
}

static bool pipelines(VulkanDevice& d, Sequence& seq, Range range) {
    auto& c = *d.mvContext;
    for (unsigned i = range.first; i < range.last; ++i) {
        auto& item = seq.items[i];
        auto& key = item.key;
        if (!key.vs || !key.ps || !item.set) return false;
        auto found = c.pipelines.find(key);
        if (found == c.pipelines.end()) {
            if (c.pipelines.size() >= 4096) return false;
            building = c.layout;
            const auto pipe = d.CreateMonolithicPipeline(key);
            building = VK_NULL_HANDLE;
            found = c.pipelines.emplace(key,pipe).first;
        }
        item.stereo = found->second;
        if (!item.stereo) return false;
    }
    return true;
}
} // namespace rhi::vk::mv
