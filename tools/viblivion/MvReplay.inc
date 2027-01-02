#include "MvCapture.h"
namespace rhi::vk::mv {
static void dynamicState(VkCommandBuffer cmd, const VulkanDevice::DynState& s) {
    vkCmdSetViewport(cmd,0,1,&s.vp);
    vkCmdSetScissor(cmd,0,1,&s.sc);
    vkCmdSetCullMode(cmd,s.cull);
    vkCmdSetFrontFace(cmd,VK_FRONT_FACE_CLOCKWISE);
    vkCmdSetDepthTestEnable(cmd,s.depthTest);
    vkCmdSetDepthWriteEnable(cmd,s.depthWrite);
    vkCmdSetDepthCompareOp(cmd,s.depthOp);
    vkCmdSetStencilTestEnable(cmd,s.stencilTest);
    auto face = [&](VkStencilFaceFlags side, const uint32_t* f) {
        vkCmdSetStencilOp(cmd,side,VkStencilOp(f[0]),VkStencilOp(f[1]),VkStencilOp(f[2]),VkCompareOp(f[3]));
    };
    face(VK_STENCIL_FACE_FRONT_BIT,s.front);
    face(VK_STENCIL_FACE_BACK_BIT,s.back);
    vkCmdSetStencilCompareMask(cmd,VK_STENCIL_FACE_FRONT_AND_BACK,s.stencilMasks[0]);
    vkCmdSetStencilWriteMask(cmd,VK_STENCIL_FACE_FRONT_AND_BACK,s.stencilMasks[1]);
    vkCmdSetStencilReference(cmd,VK_STENCIL_FACE_FRONT_AND_BACK,s.stencilMasks[2]);
    vkCmdSetDepthBiasEnable(cmd,s.biasEnable);
    vkCmdSetDepthBias(cmd,s.bias[0],0.0f,s.bias[1]);
    vkCmdSetBlendConstants(cmd,s.blend);
}

struct Encoder {
    VkCommandBuffer cmd;
    VkPipelineLayout layout;
    const Pass* remap;
    const Draw* prev = nullptr;
    uint32_t previousMask = 0;

    VkImageView sample(VkImageView view) const {
        if (remap && view == remap->color.sample) return remap->color.leftSample;
        if (remap && view == remap->depth.sample) return remap->depth.leftSample;
        return view;
    }

    void textures(const Draw& x) {
        VkWriteDescriptorSet writes[kMaxTextureStages];
        VkDescriptorImageInfo infos[kMaxTextureStages];
        unsigned count = 0;
        for (uint32_t bits = x.mask; bits; bits &= bits-1) {
            const unsigned i = __builtin_ctz(bits);
            const auto& src = x.images[i];
            if (prev && (prev->mask & (1u<<i)) && prev->images[i].view == src.view &&
                prev->images[i].sampler == src.sampler && prev->images[i].layout == src.layout) continue;
            infos[count] = {src.sampler,sample(src.view),src.layout};
            auto& w = writes[count];
            w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w.dstBinding = i < 16 ? kBindingPSSampler0+i : kBindingVSSampler0+i-16;
            w.descriptorCount = 1;
            w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            w.pImageInfo = &infos[count++];
        }
        if (count) vkCmdPushDescriptorSetKHR(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,count,writes);
    }

    void emit(const Draw& x, const Draw* other = nullptr, uint32_t mask = 0) {
        const VkPipeline pipe = mask ? x.stereo : x.pipe;
        if (!prev || (mask ? prev->stereo : prev->pipe) != pipe)
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipe);
        if (!prev || memcmp(&prev->dynamic,&x.dynamic,sizeof(x.dynamic))) dynamicState(cmd,x.dynamic);
        if (mask && previousMask != mask) {
            vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(mask),&mask);
            previousMask = mask;
        }
        const auto& y = other ? *other : x;
        VkDescriptorSet sets[] = {x.set,y.set};
        uint32_t offsets[8];
        memcpy(offsets,x.offsets,sizeof(x.offsets));
        if (mask) memcpy(offsets+4,y.offsets,sizeof(y.offsets));
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,1,mask?2:1,sets,mask?8:4,offsets);
        textures(x);
        for (uint32_t bits = x.key.bindingMask; bits; bits &= bits-1) {
            const unsigned i = __builtin_ctz(bits);
            if (prev && (prev->key.bindingMask & (1u<<i)) && prev->vb[i] == x.vb[i] &&
                prev->offset[i] == x.offset[i] && prev->stride[i] == x.stride[i]) continue;
            vkCmdBindVertexBuffers2(cmd,i,1,x.vb+i,x.offset+i,nullptr,x.stride+i);
        }
        if (x.ib) {
            if (!prev || x.ib != prev->ib || x.indexOffset != prev->indexOffset || x.indexType != prev->indexType)
                vkCmdBindIndexBuffer(cmd,x.ib,x.indexOffset,x.indexType);
            vkCmdDrawIndexed(cmd,x.count,1,x.first,x.base,0);
        } else vkCmdDraw(cmd,x.count,1,x.first,0);
        prev = &x;
    }
};

enum class Layer { normal, pair, left };

static void beginPass(VkCommandBuffer cmd, Pass p, Layer layer, const Pass* target) {
    VkRenderingInfo info{VK_STRUCTURE_TYPE_RENDERING_INFO};
    info.renderArea = p.rect;
    info.layerCount = 1;
    info.colorAttachmentCount = 1;
    info.pColorAttachments = &p.c;
    if (p.z.imageView) info.pDepthAttachment = &p.z;
    if (p.stencil) info.pStencilAttachment = &p.s;
    if (layer == Layer::pair) {
        info.viewMask = 3;
        p.c.imageView = p.color.array;
        p.z.imageView = p.s.imageView = p.depth.array;
    } else if (layer == Layer::left && target) {
        if (p.color.image == target->color.image) p.c.imageView = p.color.left;
        if (p.depth.image == target->depth.image) p.z.imageView = p.s.imageView = p.depth.left;
    }
    vkCmdBeginRendering(cmd,&info);
}

static void transition(VkCommandBuffer cmd, const Op& o) {
    VkDependencyInfo info{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    info.imageMemoryBarrierCount = 1;
    info.pImageMemoryBarriers = &o.barrier;
    vkCmdPipelineBarrier2(cmd,&info);
}

static void normal(VulkanDevice& d, Sequence& seq, unsigned start, unsigned end, const Pass* left = nullptr) {
    VkCommandBuffer cmd = d.Frame().main;
    Encoder encoder{cmd,d.m_hPipelineLayout,left};
    for (unsigned i = start; i < end; ++i) {
        const auto& o = seq.commands[i];
        switch (o.type) {
        case Op::open:
            beginPass(cmd,o.pass,left ? Layer::left : Layer::normal,left);
            encoder.prev = nullptr;
            break;
        case Op::close: vkCmdEndRendering(cmd); break;
        case Op::transition: transition(cmd,o); break;
        case Op::beginQuery: vkCmdBeginQuery(cmd,o.pool,o.slot,o.flags); break;
        case Op::endQuery: vkCmdEndQuery(cmd,o.pool,o.slot); break;
        case Op::stretch: {
            auto region = o.region;
            if (left && o.pass.color.image == left->color.image) region.srcSubresource.baseArrayLayer = 1;
            vkCmdBlitImage(cmd,o.pass.color.image,o.src,o.pass.depth.image,o.dst,1,&region,o.filter);
            break;
        }
        }
        for (unsigned j = o.at; j < seq.stop(i); ++j) encoder.emit(seq.items[j]);
    }
}

static void attachmentFence(VkCommandBuffer cmd) {
    VkMemoryBarrier2 memory{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    memory.srcStageMask = memory.dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT |
        VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
    memory.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    memory.dstAccessMask = memory.srcAccessMask | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT |
        VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
    VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dependency.memoryBarrierCount = 1;
    dependency.pMemoryBarriers = &memory;
    vkCmdPipelineBarrier2(cmd,&dependency);
}

} // namespace rhi::vk::mv
#include "MvProof.inc"
namespace rhi::vk::mv {
static uint32_t combine(VulkanDevice& d, Sequence& s, const Plan& p) {
    const auto cmd = d.Frame().main;
    normal(d,s,0,p.left.start);
    for (unsigned i = p.left.start; i < p.left.limit; ++i)
        if (s.commands[i].type == Op::transition) transition(cmd,s.commands[i]);
    Proof proof;
    proof.prepare(d,s,p);
    beginPass(cmd,p.target,Layer::pair,nullptr);
    Encoder encoder{cmd,d.mvContext->layout,nullptr};
    const auto* l = s.items+p.left.first;
    const auto* r = s.items+p.right.first;
    uint32_t pairs = 0;
    stereo_plan::merge(p.left.last-p.left.first,p.right.last-p.right.first,
        [&](unsigned i, unsigned j) { return l[i].same(r[j]); },
        [&](stereo_plan::Mask mask, unsigned i, unsigned j) {
            if (mask == stereo_plan::both) {
                if (l[i].sameFragment(r[j])) {
                    encoder.emit(r[j],l+i,mask);
                    ++pairs;
                } else {
                    encoder.emit(r[j],nullptr,stereo_plan::right);
                    encoder.emit(l[i],nullptr,stereo_plan::left);
                }
            } else encoder.emit(mask == stereo_plan::left ? l[i] : r[j],nullptr,mask);
        });
    vkCmdEndRendering(cmd);
    proof.finish(d,p.target,pairs);
    attachmentFence(cmd);
    normal(d,s,p.left.limit,p.right.start,&p.target);
    normal(d,s,p.right.limit,s.ops);
    return pairs;
}

static BenchRecord* counters;
void openTrace() {
    if (!counters) counters = BenchOpen("multiview.bin");
}

void Context::flush(VulkanDevice& d, bool attempt) {
    recording = false;
    auto& s = *list;
    Plan p{};
    bool ok = attempt && p.choose(s);
    if (ok) ok = mv::pipelines(d,s,p.left) && mv::pipelines(d,s,p.right);
    uint32_t merged = 0, separate = 0;
    if (ok) {
        merged = combine(d,s,p);
        separate = (p.left.last-p.left.first)+(p.right.last-p.right.first)-2*merged;
        ++frames;
        pairs += merged;
        singles += separate;
    } else {
        normal(d,s,0,s.ops);
        ++rejected;
    }
    if (s.draws && counters && counters[0].value < 131071) {
        const auto next = counters[0].value+1;
        timespec now{};
        clock_gettime(CLOCK_MONOTONIC,&now);
        counters[next] = {uint64_t(now.tv_sec)*1000000000+now.tv_nsec,merged,int(separate),int(s.draws)};
        counters[0].value = next;
    }
    s.reset();
    d.m_hBoundPipeline = VK_NULL_HANDLE;
    d.m_bDynValid = d.m_bPushValid = d.m_bVBValid = false;
    d.m_hBoundIB = d.m_hBoundUboBuffer = VK_NULL_HANDLE;
}
} // namespace rhi::vk::mv
