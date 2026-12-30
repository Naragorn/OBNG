#pragma once
// Linux-only probe for an isolated benchmark build. Each producer owns a
// separate mapping. No allocation, logging or lock on the steady-state path.
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

namespace {
struct BenchRecord {
    std::uint64_t timeNs;
    std::int64_t value;
    std::int32_t targets;
    std::int32_t actors;
};
static_assert(sizeof(BenchRecord) == 24, "benchmark record layout");

static BenchRecord* BenchOpen(const char* path) {
    constexpr auto bytes = sizeof(BenchRecord) * 131072;
    const int fd = open(path, O_RDWR | O_CREAT | O_EXCL, 0600);
    if (fd < 0 || ftruncate(fd, bytes)) std::abort();
    void* memory = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (memory == MAP_FAILED) std::abort();
    std::memset(memory, 0, bytes);
    return static_cast<BenchRecord*>(memory);
}

// CLOCK_MONOTONIC is also the Linux host's performance counter source.
// The header stores the row count. Never wrap and silently lose startup.
static void BenchWrite(const char* file, std::int64_t value, int targets = 0, int actors = 0) {
    static BenchRecord* const data = BenchOpen(file);
    const auto index = data[0].value + 1;
    if (index >= 131072) std::abort();
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) std::abort();
    data[index] = {std::uint64_t(t.tv_sec) * 1000000000 + t.tv_nsec, value, targets, actors};
    data[0].value = index;
}
}  // namespace
