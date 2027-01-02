#pragma once
#include "MvHooks.h"
#include <memory>
#include <new>

namespace rhi::vk::mv {
constexpr unsigned maxDraws = 12288;
constexpr unsigned maxOps = 2048;
constexpr unsigned maxViews = 512;

struct Image {
    VkImage image{};
    VkImageView sample{}, array{}, left{}, leftSample{};
    uint32_t width{}, height{};
    VkFormat format{};
    VkImageAspectFlags aspect{};
    bool ready() const { return array && left && (!sample || leftSample); }
    static Image from(const GpuImage& img) {
        return {img.image,img.sampledView,img.mvArray,img.mvLeft,img.mvSample,
                img.width,img.height,img.format,img.aspect};
    }
};

struct Pass {
    Image color, depth;
    VkRenderingAttachmentInfo c, z, s;
    VkRect2D rect;
    bool stencil;
    bool full() const {
        return color.ready() && depth.ready() && !rect.offset.x && !rect.offset.y &&
               rect.extent.width == color.width && rect.extent.height == color.height &&
               depth.width == color.width && depth.height == color.height;
    }
    bool clear() const {
        return c.loadOp == VK_ATTACHMENT_LOAD_OP_CLEAR && z.loadOp == VK_ATTACHMENT_LOAD_OP_CLEAR &&
               (!stencil || s.loadOp == VK_ATTACHMENT_LOAD_OP_CLEAR);
    }
    bool keep() const {
        return c.loadOp == VK_ATTACHMENT_LOAD_OP_LOAD && z.loadOp == VK_ATTACHMENT_LOAD_OP_LOAD &&
               (!stencil || s.loadOp == VK_ATTACHMENT_LOAD_OP_LOAD);
    }
};

struct Draw {
    PipelineKey key;
    VkPipeline pipe, stereo;
    VulkanDevice::DynState dynamic;
    VkDescriptorSet set;
    uint32_t offsets[4];
    const uint8_t* ring;
    uint64_t psInputs;
    uint32_t psCount;
    bool header, fixed;
    uint32_t mask, count, first;
    int32_t base;
    VulkanDevice::PushedImage images[kMaxTextureStages];
    VkBuffer vb[17], ib;
    VkDeviceSize offset[17], stride[17], indexOffset;
    VkIndexType indexType;
    bool same(const Draw& b) const;
    bool sameFragment(const Draw& b) const;
};

struct Op {
    enum Type { open, close, transition, beginQuery, endQuery, stretch } type;
    uint32_t at;
    Pass pass;
    VkImageMemoryBarrier2 barrier;
    VkQueryPool pool;
    uint32_t slot;
    VkQueryControlFlags flags;
    VkImageBlit region;
    VkImageLayout src, dst;
    VkFilter filter;
};

struct Sequence {
    uint32_t ops = 0, draws = 0, leftEnd = 0, right = 0;
    Op commands[maxOps];
    Draw items[maxDraws];
    uint32_t stop(uint32_t op) const { return op+1 < ops ? commands[op+1].at : draws; }
    Op& add(Op::Type type) {
        auto& step = commands[ops++];
        step.type = type;
        step.at = draws;
        return step;
    }
    void reset() { ops = draws = leftEnd = right = 0; }
};

struct Range {
    uint32_t start{}, limit{}, first{}, last{};
};

struct Plan {
    Range left, right;
    Pass target{};
    bool choose(Sequence&);
};

struct Context {
    VkPipelineLayout layout = VK_NULL_HANDLE;
    std::mutex guard;
    std::vector<VkShaderModule> shaders;
    PipelineMap pipelines;
    std::unique_ptr<Sequence> list;
    bool recording = false;
    bool verify = false;
    uint32_t frames = 0, rejected = 0;
    uint64_t pairs = 0, singles = 0;
    void flush(VulkanDevice&, bool);
};

inline bool active(const VulkanDevice& d) {
    return d.mvContext && d.mvContext->recording;
}
} // namespace rhi::vk::mv
