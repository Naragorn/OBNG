// Standalone paired GPU timestamp and byte equality test. No game or display.
#include "PresentCopy.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <numeric>
#include <vector>

namespace {
void require(bool condition, const char* message) {
    if (condition) return;
    std::fprintf(stderr, "%s\n", message);
    std::exit(1);
}

#define CHECK(call) require((call) == VK_SUCCESS, #call)
constexpr auto format = VK_FORMAT_B8G8R8A8_UNORM;
constexpr auto readLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
constexpr auto writeLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
constexpr VkImageSubresourceLayers layer{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
constexpr int samples = 100;

struct Device {
    VkInstance instance{};
    VkPhysicalDevice gpu{};
    VkDevice dev{};
    VkQueue queue{};
    VkCommandPool pool{};
    VkCommandBuffer cmd{};
    VkQueryPool queries{};
    double period{};
    uint64_t mask{};

    Device() {
        VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        CHECK(vkCreateInstance(&info, nullptr, &instance));
        uint32_t count = 0;
        CHECK(vkEnumeratePhysicalDevices(instance, &count, nullptr));
        require(count == 1, "use the pinned RADV ICD with one physical GPU");
        CHECK(vkEnumeratePhysicalDevices(instance, &count, &gpu));
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(gpu, &props);
        period = props.limits.timestampPeriod;
        std::printf("device=%s, period=%.3f ns\n", props.deviceName, period);
        VkQueueFamilyProperties family{};
        vkGetPhysicalDeviceQueueFamilyProperties(gpu, &count, &family);
        require(count == 1 && (family.queueFlags & VK_QUEUE_GRAPHICS_BIT) &&
                family.timestampValidBits > 0 && period > 0, "queue 0 lacks timestamps");
        mask = UINT64_MAX >> (64-family.timestampValidBits);
        float priority = 1.0f;
        VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        q.queueCount = 1;
        q.pQueuePriorities = &priority;
        VkDeviceCreateInfo d{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        d.queueCreateInfoCount = 1;
        d.pQueueCreateInfos = &q;
        CHECK(vkCreateDevice(gpu, &d, nullptr, &dev));
        vkGetDeviceQueue(dev, 0, 0, &queue);
        VkCommandPoolCreateInfo p{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        CHECK(vkCreateCommandPool(dev, &p, nullptr, &pool));
        VkCommandBufferAllocateInfo a{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        a.commandPool = pool;
        a.commandBufferCount = 1;
        CHECK(vkAllocateCommandBuffers(dev, &a, &cmd));
        VkQueryPoolCreateInfo t{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        t.queryType = VK_QUERY_TYPE_TIMESTAMP;
        t.queryCount = 4;
        CHECK(vkCreateQueryPool(dev, &t, nullptr, &queries));
    }

    VkDeviceMemory allocate(VkMemoryRequirements r, VkMemoryPropertyFlags flags) const {
        VkPhysicalDeviceMemoryProperties mem{};
        vkGetPhysicalDeviceMemoryProperties(gpu, &mem);
        VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        a.allocationSize = r.size;
        for (uint32_t i = 0; i < mem.memoryTypeCount; ++i) {
            if (!(r.memoryTypeBits & (1u << i)) || (mem.memoryTypes[i].propertyFlags & flags) != flags) continue;
            a.memoryTypeIndex = i;
            VkDeviceMemory block{};
            CHECK(vkAllocateMemory(dev, &a, nullptr, &block));
            return block;
        }
        std::abort();
    }

    void begin() const {
        CHECK(vkResetCommandPool(dev, pool, 0));
        VkCommandBufferBeginInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        CHECK(vkBeginCommandBuffer(cmd, &info));
    }

    void submit() const {
        CHECK(vkEndCommandBuffer(cmd));
        VkSubmitInfo s{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        s.commandBufferCount = 1;
        s.pCommandBuffers = &cmd;
        CHECK(vkQueueSubmit(queue, 1, &s, VK_NULL_HANDLE));
        CHECK(vkQueueWaitIdle(queue));
    }

    ~Device() {
        vkDestroyQueryPool(dev, queries, nullptr);
        vkDestroyCommandPool(dev, pool, nullptr);
        vkDestroyDevice(dev, nullptr);
        vkDestroyInstance(instance, nullptr);
    }
};

struct Image {
    const Device& d;
    VkImage image{};
    VkDeviceMemory memory{};
    VkImageLayout layout{VK_IMAGE_LAYOUT_UNDEFINED};

    Image(const Device& device, VkExtent3D size) : d(device) {
        VkImageCreateInfo i{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        i.imageType = VK_IMAGE_TYPE_2D;
        i.format = format;
        i.extent = size;
        i.mipLevels = i.arrayLayers = 1;
        i.samples = VK_SAMPLE_COUNT_1_BIT;
        i.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        CHECK(vkCreateImage(d.dev, &i, nullptr, &image));
        VkMemoryRequirements r{};
        vkGetImageMemoryRequirements(d.dev, image, &r);
        memory = d.allocate(r, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        CHECK(vkBindImageMemory(d.dev, image, memory, 0));
    }

    void prepare(VkImageLayout next) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.srcAccessMask = layout == VK_IMAGE_LAYOUT_UNDEFINED ? 0 : VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT;
        b.dstAccessMask = next == readLayout ? VK_ACCESS_TRANSFER_READ_BIT : VK_ACCESS_TRANSFER_WRITE_BIT;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        b.oldLayout = layout;
        b.newLayout = next;
        vkCmdPipelineBarrier(d.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                             0, nullptr, 0, nullptr, 1, &b);
        layout = next;
    }

    ~Image() {
        vkDestroyImage(d.dev, image, nullptr);
        vkFreeMemory(d.dev, memory, nullptr);
    }
};

struct Buffer {
    const Device& d;
    VkBuffer buffer{};
    VkDeviceMemory memory{};
    void* data{};

    Buffer(const Device& device, VkDeviceSize size) : d(device) {
        VkBufferCreateInfo b{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        b.size = size;
        b.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        CHECK(vkCreateBuffer(d.dev, &b, nullptr, &buffer));
        VkMemoryRequirements r{};
        vkGetBufferMemoryRequirements(d.dev, buffer, &r);
        memory = d.allocate(r, VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT);
        CHECK(vkBindBufferMemory(d.dev, buffer, memory, 0));
        CHECK(vkMapMemory(d.dev, memory, 0, size, 0, &data));
    }

    ~Buffer() {
        vkUnmapMemory(d.dev, memory);
        vkDestroyBuffer(d.dev, buffer, nullptr);
        vkFreeMemory(d.dev, memory, nullptr);
    }
};

void eligibility(VkImageBlit b) {
    using paired::exactCopy;
    require(exactCopy(format, format, b, VK_FILTER_NEAREST), "same-size transfer missed");
    require(!exactCopy(format, VK_FORMAT_B8G8R8A8_SRGB, b, VK_FILTER_NEAREST), "gamma");
    require(!exactCopy(format, format, b, VK_FILTER_LINEAR), "filter");
    b.dstOffsets[1].x--;
    require(!exactCopy(format, format, b, VK_FILTER_NEAREST), "resize");
    b.dstOffsets[1].x++;
    b.dstOffsets[0].y++;
    require(!exactCopy(format, format, b, VK_FILTER_NEAREST), "letterbox");
    b.dstOffsets[0].y--;
    b.srcOffsets[1].z = 0;
    require(!exactCopy(format, format, b, VK_FILTER_NEAREST), "depth");
}

void run(Device& d, VkExtent3D size) {
    const size_t bytes = size.width*size.height*4u;
    Image source(d, size), target(d, size);
    Buffer input(d, bytes), output(d, 2*bytes);
    uint32_t state = 0x12345678;
    for (size_t i = 0; i < bytes/4; ++i) {
        state = state*1664525u+1013904223u;
        static_cast<uint32_t*>(input.data)[i] = state;
    }
    VkBufferImageCopy region{};
    region.imageSubresource = layer;
    region.imageExtent = size;
    d.begin();
    source.prepare(writeLayout);
    vkCmdCopyBufferToImage(d.cmd, input.buffer, source.image, writeLayout, 1, &region);
    source.prepare(readLayout);
    d.submit();

    VkImageBlit b{};
    b.srcSubresource = b.dstSubresource = layer;
    b.srcOffsets[1] = b.dstOffsets[1] = {int32_t(size.width), int32_t(size.height), 1};
    eligibility(b);
    std::array<double, samples> timing[2]{};
    for (int i = -16; i < samples; ++i) {
        d.begin();
        vkCmdResetQueryPool(d.cmd, d.queries, 0, 4);
        for (int j = 0; j < 2; ++j) {
            const int path = (i&1)^j;
            target.prepare(writeLayout);
            vkCmdWriteTimestamp(d.cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, d.queries, 2*j);
            vkCmdPipelineBarrier(d.cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                 0, 0, nullptr, 0, nullptr, 0, nullptr);
            const bool copied = paired::transfer(d.cmd, source.image, target.image, b, format, format,
                                                  VK_FILTER_NEAREST, path == 1);
            require(copied == (path == 1), "wrong transfer selected");
            vkCmdWriteTimestamp(d.cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, d.queries, 2*j+1);
            if (i == samples-1) {
                target.prepare(readLayout);
                region.bufferOffset = path*bytes;
                vkCmdCopyImageToBuffer(d.cmd, target.image, readLayout, output.buffer, 1, &region);
            }
        }
        if (i == samples-1) {
            VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            m.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            m.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
            vkCmdPipelineBarrier(d.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                                 0, 1, &m, 0, nullptr, 0, nullptr);
        }
        d.submit();
        uint64_t ticks[4]{};
        CHECK(vkGetQueryPoolResults(d.dev, d.queries, 0, 4, sizeof(ticks), ticks, sizeof(uint64_t),
                                    VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT));
        if (i >= 0)
            for (int j = 0; j < 2; ++j) {
                auto dt = (ticks[j*2+1]-ticks[j*2]) & d.mask;
                require(dt > 0, "missing timestamp");
                timing[(i&1)^j][i] = dt*d.period*1e-6;
            }
    }
    for (int path = 0; path < 2; ++path) {
        const auto* pixels = static_cast<unsigned char*>(output.data)+path*bytes;
        require(std::memcmp(input.data, pixels, bytes) == 0, "transfer changed pixels");
        auto& t = timing[path];
        std::sort(t.begin(), t.end());
        std::printf("%ux%u %s matched=%zu bytes n=%d mean=%.5f median=%.5f p95=%.5f max=%.5f ms\n",
                    size.width, size.height, path ? "copy" : "blit", bytes, samples,
                    std::accumulate(t.begin(), t.end(), 0.0)/samples, t[samples/2], t[samples*95/100-1], t.back());
    }
}
} // namespace

int main() {
    Device device;
    run(device, {1280, 800, 1});
    run(device, {4036, 3376, 1});
}
