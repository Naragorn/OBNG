#include "VkHarnessGuard.h"
#include <initializer_list>
#include <sys/wait.h>

static int lookups;
extern "C" VKAPI_ATTR void VKAPI_CALL vkGetPhysicalDeviceFormatProperties(
    VkPhysicalDevice, VkFormat format, VkFormatProperties* out) {
    ++lookups;
    out->optimalTilingFeatures = format == VK_FORMAT_R8_UNORM ? VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT : 0;
}

static bool injected(const char* label) {
    const pid_t child = fork();
    if (child < 0) return false;
    if (child == 0) {
        paired::report(VK_ERROR_DEVICE_LOST, label, __FILE__, __LINE__);
        std::_Exit(1); // execution must not advance to resource retirement
    }
    int status{};
    return waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 86;
}

int main() {
    if (!paired::needsSummary() || paired::needsSummary()) return 1;
    paired::dirty = true;
    if (!paired::needsSummary() || paired::needsSummary()) return 2;
    const VkResult keep[] = {VK_SUCCESS, VK_NOT_READY, VK_SUBOPTIMAL_KHR, VK_ERROR_OUT_OF_DATE_KHR,
                             VK_TIMEOUT, VK_ERROR_OUT_OF_DEVICE_MEMORY};
    for (auto value : keep)
        if (paired::checked(value, "mock", __FILE__, __LINE__) != value) return 3;
    if (!injected("first error")) return 4;
    for (int i = 0; i < 55; ++i)
        if (paired::report(VK_ERROR_UNKNOWN, "mock", __FILE__, __LINE__) != (i < 50)) return 5;
    if (!injected("after log limit")) return 6;
    for (bool same : {true, false}) {
        for (auto format : {VK_FORMAT_R8_UNORM, VK_FORMAT_R8_UINT}) {
            if (paired::linear(nullptr, format, same) != (!same && format == VK_FORMAT_R8_UNORM)) return 7;
        }
    }
    return lookups == 2 ? 0 : 8;
}
