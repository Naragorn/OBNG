// Private timer sampler. The game owns these arrays, never retain a data pointer.
namespace pose {
struct Header {
    ULONGLONG tick;
    std::uintptr_t host, mesh;
    unsigned slot, count;
    double origin[3];
};
struct Array {
    const void* data;
    int count, capacity;
};
struct Frame {
    Header header;
    unsigned char bones[1024][96];
};
static_assert(sizeof(Header) == 56 && sizeof(Array) == 16 && offsetof(Frame, bones) == 56);

bool fetch(const void* ptr, void* dest, SIZE_T length)
{
    SIZE_T bytes = 0;
    return ptr && ReadProcessMemory(GetCurrentProcess(), ptr, dest, length, &bytes) && bytes == length;
}

void collect(HANDLE& file, Header h)
{
    static Frame frame;
    const auto* mesh = reinterpret_cast<const char*>(h.mesh);
    unsigned index = 0;
    Array active {};
    if (!mesh || !fetch(mesh + 0x680, &index, sizeof(index)) || index > 1)
        return;
    const auto* slot = mesh + 0x638 + sizeof(Array) * index;
    if (!fetch(slot, &active, sizeof(active)) || active.count < 1 || active.count > 1024 ||
        active.capacity < active.count)
        return;
    h.count = static_cast<unsigned>(active.count);
    const auto size = h.count * sizeof(frame.bones[0]);
    if (!fetch(active.data, frame.bones, size))
        return;
    Array check {};
    unsigned end = 0;
    if (!fetch(slot, &check, sizeof(check)) || check.data != active.data || check.count != active.count ||
        !fetch(mesh + 0x680, &end, sizeof(end)) || end != index)
        return;
    frame.header = h;
    DWORD written = 0;
    const auto length = static_cast<DWORD>(sizeof(Header) + size);
    if (!WriteFile(file, &frame, length, &written, nullptr) || written != length) {
        CloseHandle(file);
        file = nullptr;
    }
}

void sample(ULONGLONG tick, const Gate& g, const void* host)
{
    static HANDLE trace = INVALID_HANDLE_VALUE;
    if (!trace || !host || !g.valid || !g.same || g.mode != 2 || !canRelease(g))
        return;
    if (trace == INVALID_HANDLE_VALUE) {
        char name[MAX_PATH];
        std::snprintf(name, sizeof(name), "%s.bones", prefix);
        trace = CreateFileA(name, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (trace == INVALID_HANDLE_VALUE)
            return;
    }
    const auto* root = read<const char*>(host, 0x1a0);
    Header h { tick, reinterpret_cast<std::uintptr_t>(host), 0, 0x320, 0, {} };
    if (!root || !fetch(root + 0x280, h.origin, sizeof(h.origin)))
        return;
    h.mesh = read<std::uintptr_t>(host, h.slot);
    collect(trace, h);
    const auto body = read<std::uintptr_t>(host, 0x748);
    if (trace && body && body != h.mesh) {
        h.slot = 0x748;
        h.mesh = body;
        collect(trace, h);
    }
}
} // namespace pose
