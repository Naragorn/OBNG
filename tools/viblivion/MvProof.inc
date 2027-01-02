// Diagnostic only. Draw each eye's exact captured inputs through the old
// pipeline immediately before the multiview clear. Read both layers after
// the fused draw. No camera, shader time, animation or foliage can advance.
namespace rhi::vk::mv {
struct Proof {
    VkDeviceSize pixels = 0;
    GpuBuffer readback{};
    double time = 0;
    bool enabled() const { return readback.buffer != VK_NULL_HANDLE; }

    void transfer(VkCommandBuffer cmd, const Image& image, unsigned layer,
                  VkImageLayout layout, VkDeviceSize base) const {
        VkImageMemoryBarrier2 b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        b.srcStageMask = VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT;
        b.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        b.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT | VK_ACCESS_2_MEMORY_READ_BIT;
        b.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.oldLayout = layout;
        b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        b.image = image.image;
        b.subresourceRange = {image.aspect,0,1,layer,1};
        VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dep.imageMemoryBarrierCount = 1;
        dep.pImageMemoryBarriers = &b;
        vkCmdPipelineBarrier2(cmd,&dep);
        VkBufferImageCopy copy{};
        copy.imageExtent = {image.width,image.height,1};
        copy.bufferOffset = base;
        copy.imageSubresource = {image.aspect & ~VK_IMAGE_ASPECT_STENCIL_BIT,0,layer,1};
        vkCmdCopyImageToBuffer(cmd,image.image,b.newLayout,readback.buffer,1,&copy);
        if (image.aspect & VK_IMAGE_ASPECT_STENCIL_BIT) {
            copy.bufferOffset += pixels*4;
            copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_STENCIL_BIT;
            vkCmdCopyImageToBuffer(cmd,image.image,b.newLayout,readback.buffer,1,&copy);
        }
        std::swap(b.oldLayout,b.newLayout);
        std::swap(b.srcStageMask,b.dstStageMask);
        std::swap(b.srcAccessMask,b.dstAccessMask);
        vkCmdPipelineBarrier2(cmd,&dep);
    }

    VkDeviceSize stride() const { return (13*pixels+255)&~VkDeviceSize(255); }

    void copy(VkCommandBuffer cmd, const Pass& p, unsigned layer, unsigned slot) const {
        transfer(cmd,p.color,layer,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,stride()*slot);
        transfer(cmd,p.depth,layer,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,stride()*slot+pixels*8);
    }

    void prepare(VulkanDevice& d, Sequence& seq, const Plan& p) {
        if (!d.mvContext->verify) return;
        timespec t{};
        clock_gettime(CLOCK_MONOTONIC,&t);
        time = double(t.tv_sec)+t.tv_nsec*1e-9;
        static const double epoch = time;
        static unsigned samples[2]{};
        const unsigned zone = time-epoch >= 51;
        const double age = time-epoch-(zone?51:20);
        if (age < 0 || age > 12 || samples[zone] >= 2 || age < 4*samples[zone]) return;
        const auto& target = p.target;
        if (target.depth.format != VK_FORMAT_D32_SFLOAT_S8_UINT ||
            target.color.format != VK_FORMAT_R16G16B16A16_SFLOAT) return;
        pixels = VkDeviceSize(target.color.width)*target.color.height;
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = stride()*6;
        info.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        VmaAllocationCreateInfo host{};
        host.usage = VMA_MEMORY_USAGE_AUTO_PREFER_HOST;
        host.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        host.requiredFlags = VK_MEMORY_PROPERTY_HOST_CACHED_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
        VmaAllocationInfo memory{};
        if (vmaCreateBuffer(d.m_hAllocator,&info,&host,&readback.buffer,&readback.alloc,&memory) != VK_SUCCESS) {
            d.mvContext->verify = false;
            fprintf(stderr,"MvProof unavailable: insufficient cached readback memory\n");
            return;
        }
        readback.mapped = static_cast<uint8_t*>(memory.pMappedData);
        const auto cmd = d.Frame().main;
        for (unsigned i = 0; i != 4; ++i) {
            const auto eye = i%2 ? p.left : p.right;
            beginPass(cmd,target,Layer::normal,nullptr);
            Encoder encoder{cmd,d.m_hPipelineLayout,nullptr};
            for (auto k = eye.first; k < eye.last; ++k) encoder.emit(seq.items[k]);
            vkCmdEndRendering(cmd);
            copy(cmd,target,0,i < 2 ? i : i+2);
        }
        ++samples[zone];
    }

    void report(VulkanDevice& d, unsigned merged) {
        if (vmaInvalidateAllocation(d.m_hAllocator,readback.alloc,0,VK_WHOLE_SIZE) != VK_SUCCESS) std::abort();
        if (!memcmp(readback.mapped,readback.mapped+stride(),8*pixels)) std::abort();
        for (unsigned i = 0; i < 2; ++i) {
            const auto* a = readback.mapped+i*stride();
            const auto* b = a+2*stride();
            const auto* aa = a+4*stride();
            const bool repeated = memcmp(a,aa,pixels*13) == 0;
            fprintf(stderr,"MvRepeat layer=%u exact=%u\n",i,unsigned(repeated));
            unsigned maxDelta = 0;
            size_t changedPixels = 0;
            if (memcmp(a,b,pixels*8)) {
                for (uint64_t j = 0; j < pixels*8; j += 8) {
                    if (!memcmp(a+j,b+j,8)) continue;
                    ++changedPixels;
                    for (int k = 0; k < 8; k += 2) {
                        uint16_t x,y;
                        memcpy(&x,a+j+k,2);
                        memcpy(&y,b+j+k,2);
                        if (x != y && changedPixels < 7)
                            fprintf(stderr,"MvPixel idx=%llu channel=%u ref=%04x new=%04x\n",
                                static_cast<unsigned long long>(j/8),k/2,unsigned(x),unsigned(y));
                        maxDelta = std::max(maxDelta,unsigned(std::abs(int(x)-int(y))));
                    }
                }
            }
            auto diff = [a,b](VkDeviceSize first, VkDeviceSize end) {
                size_t different = 0;
                if (!memcmp(a+first,b+first,end-first)) return different;
                for (auto j = first; j < end; ++j) different += (a[j] != b[j]);
                return different;
            };
            fprintf(stderr,"MvProof time=%.6f layer=%u pixels=%llu pairs=%u hdr=%zu z=%zu stencil=%zu changed=%zu delta=%u\n",
                time,i,static_cast<unsigned long long>(pixels),merged,
                diff(0,8*pixels),diff(8*pixels,12*pixels),diff(12*pixels,13*pixels),changedPixels,maxDelta);
        }
        d.DestroyBuffer(readback);
    }

    void finish(VulkanDevice& d, const Pass& target, unsigned merged) {
        if (!enabled()) return;
        for (unsigned i = 0; i != 2; ++i) copy(d.Frame().main,target,i,i+2);
        d.Frame().deferred.emplace_back([check=*this,&d,merged]() mutable { check.report(d,merged); });
    }
};
} // namespace rhi::vk::mv
