// Diagnostic worker state, shared only while the producer waits in
// SyncExec. Input storage stays bound for the duration of a replay.
struct ClearReplay {
    VulkanDevice::PendingClear pending{};
    GpuImage* image{};
    bool test{},folded{};
};
inline thread_local ClearReplay* activeReplay{};
