#pragma once
// Private diagnostic only. All mode changes and queries run on the worker.
namespace rhi { namespace vk { namespace fragment {
struct Replay {
    uint32_t id{}, mode{};
};
inline Replay& replay() {
    static thread_local Replay value{};
    return value;
}
bool eligible(VulkanDevice&, unsigned tag);
bool measure(VulkanDevice&, bool indexed, uint32_t count, uint32_t start, int32_t base);
} } }
